#!/usr/bin/env python3
"""Rewrite the translator's shards to the leaner helpers of lean/guest_lean.h.

    python3 tools/lean-shards.py ~/nx/basara3-nx/generated/build_shards/base_common [--jobs 6]

Runs between the translation and the compile (tools/build-basara3.sh). The
translator's own text is kept in lean_orig/ beside the shards, so a run always
starts from it and running twice gives the same files; a shard whose result
does not change is not touched (and not compiled again).

What it does to a function (why: switch/basara3-nx/lean/guest_lean.h):
  - guest addresses `(rN + d)` become Lean::At{rN, d}, or Lean::OnStack{r1, d}
    when the base is r1 or was set from it in the same block;
  - r13 and r2 are their link-time constants;
  - FPRs that hold a single on every path are carried as floats beside the
    double (fN_s), found by a forward data-flow over the function's blocks;
  - psq_l/psq_st with GQR0 are pairs of floats;
  - calls go through Lean::IndirectCall / Lean::DirectCall.
"""
import argparse
import multiprocessing
import os
import re
import sys

SDA = {"r13": 0x808FA520, "r2": 0x808FC1C0}
MAX_DISPLACEMENT = 32768
MARK = "// lean-shards\n"

FPR = r"(?:cached_)?f\d+"
RE_FUNCTION = re.compile(r'^(?:extern "C" |static |inline )*[\w:<>]+ (?:MKW_\w+ )?(func_\w+)\(.*\)$')
RE_LABEL = re.compile(r"^(loc_\w+):")
RE_GOTO = re.compile(r"\bgoto (loc_\w+);")
RE_FASSIGN = re.compile(r"^(\s*)(" + FPR + r")\.d = (.*);$")
RE_FKILL = re.compile(r"(?<![\w.>])(" + FPR + r")(?:\.\w+)* *=(?!=)")
RE_FUSE = re.compile(r"(?<![\w.>])(" + FPR + r")\.d\b(?! *=(?!=))")
RE_ASSIGN = re.compile(r"^\s*(?:const )?(?:uint32_t )?(\w+) = (.*);$")
RE_WRITTEN = re.compile(r"(?<![\w.>\]])([A-Za-z_]\w*) *(?:[-+*/&|^]|<<|>>)?=(?!=)")
RE_ALIAS = re.compile(r"^\((\w+) \+ (-?\d+)\)$")
RE_BASE = re.compile(r"^\((\w+) \+ (-?\d+)\)$")
RE_IDENT = re.compile(r"^[A-Za-z_]\w*$")
SINGLE_CALLS = ("PpcFmulsInline(", "static_cast<double>(PpcForceSingleValueInline(", "PPC_PsToScalarInline(",
                "PpcBitCastToFloatInline(")
FUSED = {"PPC_Fmadds(": "Lean::Fmadds(", "PPC_Fmsubs(": "Lean::Fmsubs(",
         "PPC_Fnmadds(": "Lean::Fnmadds(", "PPC_Fnmsubs(": "Lean::Fnmsubs("}
RE_FLAT = re.compile(r"MemoryInline::Flat(Read|Write)(?:Ram)?(Float)?(8|16|32|64)\(")
RE_RESOLVED_FLOAT = re.compile(r"MemoryInline::(Read|Write)ResolvedFloat32\(")
RE_RANGE = re.compile(r"MemoryInline::ResolveRangeHost\(")
RE_PSQ = re.compile(r"PPC_Psq(L|St)(Stack|Gqr)?Inline<([01])u, 0u>\(ctx, ")
RE_INDIRECT = re.compile(r"\bInvokeIndirectCpu\(")
RE_DIRECT = re.compile(r"\bInvokeDirectCpu<")


def closing(text, start):
    """Index of the parenthesis closing the one that ends just before start."""
    depth = 0
    for i in range(start, len(text)):
        c = text[i]
        if c == "(":
            depth += 1
        elif c == ")":
            if depth == 0:
                return i
            depth -= 1
    return -1


def arguments(text):
    """Top-level comma split (parentheses, braces and template brackets)."""
    out, depth, last = [], 0, 0
    for i, c in enumerate(text):
        if c in "({[":
            depth += 1
        elif c in ")}]":
            depth -= 1
        elif c == "<" and text[max(0, i - 4):i].endswith("cast"):
            depth += 1
        elif c == ">" and depth and text[i + 1:i + 2] == "(":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(text[last:i].strip())
            last = i + 1
    out.append(text[last:].strip())
    return out


class Function:
    def __init__(self, lines):
        self.lines = lines
        text = "".join(lines)
        self.constants = {
            r: v for r, v in SDA.items()
            if not re.search(r"(?<![\w.])" + r + r" [-+|&^]?= (?!ctx->gpr\[" + r[1:] + r"\];)", text)
        }
        # (nothing the generator writes loops inside a block; if it ever does,
        # the straight-line reading below would be wrong)
        self.flow = not re.search(r"\b(?:for|while|do|switch)\b[^;\n]*[({]", text) or self.only_switch(text)
        self.has_r1 = re.search(r"\br1\b", text) is not None
        self.entry = {}   # label -> known singles on entry
        self.used = set()

    @staticmethod
    def only_switch(text):
        return not re.search(r"\b(?:for|while)\s*\(|\bdo\s*\{", text)

    # ---- the data-flow: which FPRs hold a single ----

    def single(self, expr, known):
        """Does this right-hand side leave a single in the register?"""
        if expr.startswith("MemoryInline::FlatReadFloat32(") or expr.startswith("MemoryInline::ReadResolvedFloat32("):
            return True
        if any(expr.startswith(c) for c in SINGLE_CALLS) or any(expr.startswith(c) for c in FUSED):
            return True
        m = re.match(r"^(?:\(-\()?(" + FPR + r")\.d(?:\)\))?$", expr) or \
            re.match(r"^std::fabs\((" + FPR + r")\.d\)$", expr)
        if m:
            return m.group(1) in known
        if expr.startswith("PPC_Fsel(") and closing(expr, 9) == len(expr) - 1:
            args = arguments(expr[9:-1])
            return len(args) == 3 and all(
                (m := re.match(r"^(" + FPR + r")\.d$", a)) and m.group(1) in known for a in args[1:])
        return False

    def step(self, line, known):
        """The set after one line."""
        if "f" not in line or "=" not in line:
            return known
        m = RE_FASSIGN.match(line)
        if m:
            reg, single = m.group(2), self.single(m.group(3), known)
            if len(m.group(1)) == 4:
                return known | {reg} if single else known - {reg}
            # (inside an `if`: only what holds on both ways round it)
            return known if single and reg in known else known - {reg}
        killed = set(RE_FKILL.findall(line))
        return known - killed if killed else known

    def solve(self):
        if not self.flow:
            return
        blocks, name, body = [], None, []
        for line in self.lines:
            m = RE_LABEL.match(line)
            if m:
                blocks.append((name, body))
                name, body = m.group(1), []
            else:
                body.append(line.rstrip("\n"))
        blocks.append((name, body))
        index = {b[0]: i for i, b in enumerate(blocks) if b[0]}
        entry = [None] * len(blocks)
        entry[0] = frozenset()
        work = [0]
        while work:
            i = work.pop()
            known = entry[i]
            falls = True

            def reach(j, state):
                new = state if entry[j] is None else entry[j] & state
                if new != entry[j]:
                    entry[j] = new
                    work.append(j)

            for line in blocks[i][1]:
                if "goto " in line:
                    for target in RE_GOTO.findall(line):
                        if target in index:
                            reach(index[target], known)
                known = self.step(line, known)
                stripped = line.strip()
                if stripped:
                    if line.startswith("    goto ") or line.startswith("    return"):
                        falls = False
                    elif stripped not in "{}":
                        falls = True
            if falls and i + 1 < len(blocks):
                reach(i + 1, known)
        self.entry = {b[0]: (entry[i] or frozenset()) for i, b in enumerate(blocks)}

    # ---- the rewriting ----

    def address(self, text, alias, extra=0):
        m = RE_BASE.match(text)
        if m:
            base, offset = m.group(1), int(m.group(2)) + extra
        elif RE_IDENT.match(text):
            base, offset = text, extra
        else:
            return "Lean::At{static_cast<uint32_t>(%s), %d}" % (text, extra)
        seen = set()
        while base in alias and base not in seen:
            seen.add(base)
            base, more = alias[base]
            offset += more
        if abs(offset) > MAX_DISPLACEMENT:
            return "Lean::At{static_cast<uint32_t>(%s), %d}" % (text, extra)
        return "Lean::%s{%s, %d}" % ("OnStack" if base == "r1" else "At", base, offset)

    def floats(self, text, known):
        """Reads of known singles, as the singles they are."""
        if ".d" not in text or not known:
            return text

        def one(m):
            reg = m.group(1)
            if reg not in known:
                return m.group(0)
            self.used.add(reg)
            return "double(%s_s)" % reg

        return RE_FUSE.sub(one, text)

    def rewrite_access(self, line, known, alias):
        # stores and integer loads: MemoryInline::Flat*(address[, value])
        while True:
            m = RE_FLAT.search(line)
            if not m:
                break
            end = closing(line, m.end())
            args = arguments(line[m.end():end])
            kind, is_float, bits = m.group(1), m.group(2), m.group(3)
            where = self.address(args[0], alias)
            if kind == "Read":
                name = "Lean::ReadFloat64" if is_float and bits == "64" else \
                       "Lean::LoadSingle" if is_float else "Lean::Read" + bits
                new = "%s(%s)" % (name, where)
            else:
                new = self.store("Lean::", bits if is_float else None, [where], args[1], known) if is_float \
                    else "Lean::Write%s(%s, %s)" % (bits, where, self.floats(args[1], known))
            line = line[:m.start()] + new + line[end + 1:]
        while True:
            m = RE_RESOLVED_FLOAT.search(line)
            if not m:
                break
            end = closing(line, m.end())
            args = arguments(line[m.end():end])
            if m.group(1) == "Read":
                new = "Lean::LoadResolvedSingle(%s)" % ", ".join(args)
            else:
                new = self.store("Lean::", "Resolved", args[:3], args[3], known)
            line = line[:m.start()] + new + line[end + 1:]
        m = RE_RANGE.search(line)
        if m:
            end = closing(line, m.end())
            base, low, _, needs_read, needs_write = arguments(line[m.end():end])
            line = "%sLean::Range<%s, %s>(%s)%s" % (
                line[:m.start()], needs_read, needs_write, self.address(base, alias, int(low)), line[end + 1:])
        m = RE_PSQ.search(line)
        if m and (m.group(2) != "Gqr" or line.startswith("mkw_gqr0, ", m.end())):
            end = closing(line, m.end())
            args = arguments(line[m.end():end])
            if m.group(2) == "Gqr":
                args = args[1:]
            if m.group(2) == "Stack" and self.has_r1:
                where = self.address(args[0], alias)
                if "OnStack" not in where:
                    where = "Lean::OnStack{r1, static_cast<int32_t>(%s - r1)}" % args[0]
            else:
                where = self.address(args[0], alias)
            many = "One" if m.group(3) == "1" else "Pair"
            new = "Lean::Load%s(%s)" % (many, where) if m.group(1) == "L" else \
                  "Lean::Store%s(%s, %s)" % (many, where, self.floats(args[1], known))
            line = line[:m.start()] + new + line[end + 1:]
        return line

    def store(self, prefix, form, where, value, known):
        m = re.match(r"^(" + FPR + r")\.d$", value)
        target = ", ".join(where)
        if form == "64":
            return "%sWriteFloat64(%s, %s)" % (prefix, target, self.floats(value, known))
        resolved = form == "Resolved"
        if m and m.group(1) in known:
            self.used.add(m.group(1))
            return "%s%s(%s, %s_s)" % (prefix, "StoreResolvedSingle" if resolved else "StoreSingle", target, m.group(1))
        return "%s%s(%s, %s)" % (prefix, "WriteResolvedFloat32" if resolved else "WriteFloat32", target,
                                 self.floats(value, known))

    def assign_float(self, m, known, alias):
        """fN.d = expression, keeping fN_s beside it when the result is a single."""
        indent, reg, expr = m.groups()
        single = self.flow and self.single(expr, known)
        if not single:
            return "%s%s.d = %s;" % (indent, reg, self.floats(self.rewrite_access(expr, known, alias), known))
        self.used.add(reg)
        copy = re.match(r"^(" + FPR + r")\.d$", expr)
        negated = re.match(r"^\(-\((" + FPR + r")\.d\)\)$", expr)
        absolute = re.match(r"^std::fabs\((" + FPR + r")\.d\)$", expr)
        for found in (copy, negated, absolute):
            if found:
                self.used.add(found.group(1))
        if copy:
            value = copy.group(1) + "_s"
        elif negated:
            value = "-%s_s" % negated.group(1)
        elif absolute:
            value = "__builtin_fabsf(%s_s)" % absolute.group(1)
        else:
            fused = next((c for c in FUSED if expr.startswith(c)), None)
            if fused and closing(expr, len(fused)) == len(expr) - 1:
                args = arguments(expr[len(fused):-1])
                if len(args) == 3 and all((a := re.match(r"^(" + FPR + r")\.d$", x)) and a.group(1) in known
                                          or x.startswith("PPC_PsToScalarInline(") for x in args):
                    expr = FUSED[fused] + expr[len(fused):]
            value = "static_cast<float>(%s)" % self.floats(self.rewrite_access(expr, known, alias), known)
            if value.startswith("static_cast<float>(Lean::Load"):
                value = value[len("static_cast<float>("):-1]
        return "%s%s_s = %s; %s.d = %s_s;" % (indent, reg, value, reg, reg)

    def rewrite(self):
        self.solve()
        out, known, alias = [], self.entry.get(None, frozenset()), {}
        for raw in self.lines:
            line = raw.rstrip("\n")
            stripped = line.lstrip()
            m = RE_LABEL.match(line)
            if m:
                known, alias = self.entry.get(m.group(1), frozenset()), {}
                out.append(raw)
                continue
            if not stripped or stripped.startswith("//") or stripped.startswith("#") or line in "{}":
                out.append(raw)
                continue
            before = known
            known = self.step(line, known) if self.flow else known
            m = RE_FASSIGN.match(line)
            if m:
                line = self.assign_float(m, before, alias)
            else:
                if "MemoryInline::" in line or "PPC_Psq" in line:
                    line = self.rewrite_access(line, before, alias)
                line = self.floats(line, before) if self.flow else line
                if "Invoke" in line:
                    line = RE_INDIRECT.sub("Lean::IndirectCall(", line)
                    line = RE_DIRECT.sub("Lean::DirectCall<", line)
                for reg, value in self.constants.items():
                    line = line.replace("%s = ctx->gpr[%s];" % (reg, reg[1:]), "%s = 0x%08Xu;" % (reg, value))
            # what a register was set from, while neither changes
            for name in RE_WRITTEN.findall(raw):
                alias.pop(name, None)
                for other in [k for k, v in alias.items() if v[0] == name]:
                    del alias[other]
            m = RE_ASSIGN.match(raw.rstrip("\n"))
            if m and raw.startswith("    ") and raw[4:5] != " ":
                name, value = m.groups()
                a = RE_ALIAS.match(value)
                if a and a.group(1) != name and abs(int(a.group(2))) <= MAX_DISPLACEMENT:
                    alias[name] = (a.group(1), int(a.group(2)))
                elif value == "r1" and name != "r1":
                    alias[name] = ("r1", 0)
            out.append(line + "\n")
        if self.used:
            for i, line in enumerate(out):
                if line.startswith("{"):
                    out.insert(i + 1, "    float %s;\n" % ", ".join(
                        "%s_s = 0.0f" % r for r in sorted(self.used)))
                    break
        return out


def convert(text):
    out, body, inside = [], [], False
    included = False
    for line in text.splitlines(keepends=True):
        if inside:
            body.append(line)
            if line.startswith("}") and len(body) > 2 and depth_closed(body):
                out.extend(Function(body).rewrite())
                body, inside = [], False
            continue
        if not included and line.startswith('#include "abi_bridge.h"'):
            out.append(line)
            out.append('#include "guest_lean.h"\n')
            included = True
            continue
        if RE_FUNCTION.match(line.rstrip("\n")):
            inside, body = True, [line]
            continue
        out.append(line)
    if inside:
        raise RuntimeError("a function never ends: " + body[0])
    return MARK + "".join(out)


def depth_closed(body):
    """Is the function whose lines these are complete? (blocks close at column 0 too)"""
    # the function's own brace is the first line's; blocks follow a label
    depth = getattr(depth_closed, "depth", None)
    if depth is None or depth[0] is not body:
        depth_closed.depth = depth = [body, 0, 0]
    for line in body[depth[2]:]:
        if line.startswith("{"):
            depth[1] += 1
        elif line.startswith("}"):
            depth[1] -= 1
    depth[2] = len(body)
    return depth[1] == 0


def run(job):
    path, keep = job
    with open(path, encoding="utf-8") as f:
        text = f.read()
    original = os.path.join(keep, os.path.basename(path))
    if text.startswith(MARK):
        with open(original, encoding="utf-8") as f:
            source = f.read()
    else:
        source = text
        with open(original, "w", encoding="utf-8") as f:
            f.write(source)
    new = convert(source)
    if new != text:
        with open(path, "w", encoding="utf-8") as f:
            f.write(new)
        return 1
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("shards")
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--stdout", help="one shard file: print its converted text and change nothing")
    args = parser.parse_args()
    if args.stdout:
        with open(args.stdout, encoding="utf-8") as f:
            sys.stdout.write(convert(f.read()))
        return
    keep = os.path.join(args.shards, "lean_orig")
    os.makedirs(keep, exist_ok=True)
    files = sorted(f for f in os.listdir(args.shards) if f.endswith(".cpp"))
    for name in os.listdir(keep):  # (shards are named after their content: drop what is gone)
        if name not in files:
            os.remove(os.path.join(keep, name))
    with multiprocessing.Pool(args.jobs) as pool:
        changed = sum(pool.imap_unordered(run, [(os.path.join(args.shards, f), keep) for f in files]))
    print("lean-shards: %d shards, %d rewritten" % (len(files), changed))


if __name__ == "__main__":
    main()
