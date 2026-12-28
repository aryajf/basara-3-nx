// "Update game" of the start menu: the newest release of the port's GitHub
// repository, its .nro downloaded over the one that is running. The repository
// is private (the NRO holds Capcom's translated code), so the player puts a
// read-only token of their own on the card:
//   sdmc:/switch/basara3-nx/update.ini
//       token = github_pat_...
//       repo = owner/name        (optional)
// The token is never part of the NRO, of a log or of the repository.
#if defined(__SWITCH__)

#include <switch.h>

#include <curl/curl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include "basara3_frontend.inc"
#include "basara3_release.inc"
#include "switch_layout.h"

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

extern "C" int __system_argc;  // (libnx: the command line, argv[0] the NRO)
extern "C" char** __system_argv;

namespace b3 {
namespace {

using T = b3text::Id;
using b3text::Fill;

constexpr const char* kRepo = "aryajf/basara-3-nx";

std::mutex g_lock;
UpdateStatus g_status;
b3release::Release g_release;
// One worker at a time. Leaving the screen only asks it to stop: a name that
// does not resolve or a server that does not answer takes seconds to give up,
// and the menu must not wait for that (libnx has no detach, so the thread is
// joined before the next one).
std::thread& g_worker = *new std::thread;
std::atomic<bool> g_busy{false};
std::atomic<bool> g_cancel{false};

// from the worker: nothing once the player has left
void Set(UpdatePhase phase, const std::string& message, int permille = -1) {
    std::lock_guard<std::mutex> held(g_lock);
    if (!g_cancel.load()) {
        g_status = {phase, message, permille};
    }
}

std::string ReadFile(const char* path) {
    std::string out;
    if (FILE* f = std::fopen(path, "rb")) {
        char buffer[1024];
        size_t n;
        while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0 && out.size() < 16384) {
            out.append(buffer, n);
        }
        std::fclose(f);
    }
    return out;
}

std::string SelfPath() {
    if (__system_argc > 0 && __system_argv[0] != nullptr) {
        const std::string self = __system_argv[0];
        if (self.size() > 4 && self.compare(self.size() - 4, 4, ".nro") == 0) {
            return self;
        }
    }
    return WIINX_GAME_PATH("basara3-nx.nro");
}

// sockets and curl, for as long as one of the two operations runs
struct Network {
    bool sockets = false, usable = false, curl = false;
    Network() {
        // (the toolkit's UDP log may have started them already)
        const Result rc = socketInitializeDefault();
        sockets = R_SUCCEEDED(rc);
        usable = sockets || rc == MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized);
        curl = usable && curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    }
    ~Network() {
        if (curl) {
            curl_global_cleanup();
        }
        if (sockets) {
            socketExit();
        }
    }
};

int Progress(void*, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
    if (total > 0) {
        std::lock_guard<std::mutex> held(g_lock);
        if (g_status.phase == UpdatePhase::Downloading) {
            g_status.permille = static_cast<int>(now * 1000 / total);
        }
    }
    return g_cancel.load() ? 1 : 0;
}

size_t IntoString(char* data, size_t size, size_t count, void* into) {
    auto* out = static_cast<std::string*>(into);
    if (out->size() > 1024 * 1024) {
        return 0;
    }
    out->append(data, size * count);
    return size * count;
}

size_t IntoFile(char* data, size_t size, size_t count, void* into) {
    return std::fwrite(data, size, count, static_cast<FILE*>(into));
}

// the HTTP status, or 0 with `error` filled
long Fetch(const std::string& url, const std::string& token, const char* accept, curl_write_callback write, void* into,
           std::string& error) {
    CURL* c = curl_easy_init();
    if (c == nullptr) {
        error = "curl tidak bisa dimulai";
        return 0;
    }
    curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, accept);
    headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");
    if (!token.empty()) {
        // (curl drops it when GitHub redirects the file to another host)
        headers = curl_slist_append(headers, ("Authorization: Bearer " + token).c_str());
    }
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "basara3-nx");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 40L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, into);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, Progress);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 256L * 1024);
    const CURLcode result = curl_easy_perform(c);
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (result != CURLE_OK) {
        error = curl_easy_strerror(result);
        status = 0;
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);
    return status;
}

void Check(std::string current) {
    const std::string config = ReadFile(WIINX_GAME_PATH("update.ini"));
    const std::string token = b3release::Setting(config, "token");
    std::string repo = b3release::Setting(config, "repo");
    if (repo.empty()) {
        repo = kRepo;
    }
    Network net;
    if (!net.curl) {
        SwitchBootLogExternal("[update] the network would not start");
        Set(UpdatePhase::Failed, Say(T::NoNetwork));
        return;
    }
    std::string body, error;
    const long status = Fetch("https://api.github.com/repos/" + repo + "/releases/latest", token,
                              "Accept: application/vnd.github+json", IntoString, &body, error);
    char line[200];
    std::snprintf(line, sizeof(line), "[update] releases/latest: HTTP %ld %s", status, error.c_str());
    SwitchBootLogExternal(line);
    if (g_cancel.load()) {
        return;
    }
    if (status == 0) {
        Set(UpdatePhase::Failed, Fill(Say(T::NoGitHub), {error}));
    } else if (status == 401) {
        Set(UpdatePhase::Failed, Say(T::BadToken));
    } else if (status == 404 && token.empty()) {
        Set(UpdatePhase::Failed, Say(T::NeedToken));
    } else if (status == 404) {
        Set(UpdatePhase::Failed, Fill(Say(T::NoRelease), {repo}));
    } else if (status != 200) {
        Set(UpdatePhase::Failed, Fill(Say(T::HttpError), {std::to_string(status)}));
    } else {
        b3release::Release release;
        if (!b3release::Read(body, release)) {
            Set(UpdatePhase::Failed, Say(T::BadAnswer));
        } else if (!b3release::Newer(release.tag, current)) {
            Set(UpdatePhase::UpToDate, Fill(Say(T::UpToDate), {current, release.tag}));
        } else if (release.assetUrl.empty()) {
            Set(UpdatePhase::Failed, Fill(Say(T::NoNro), {release.tag}));
        } else {
            g_release = release;
            Set(UpdatePhase::Available, Fill(Say(T::Available), {release.tag, current,
                                                                std::to_string(release.size / (1024 * 1024))}));
        }
    }
}

bool Matches(const std::string& path, const b3release::Release& release, std::string& why) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        why = Say(T::WhyOpen);
        return false;
    }
    std::vector<unsigned char> buffer(1024 * 1024);
    Sha256Context sha;
    sha256ContextCreate(&sha);
    uint64_t total = 0;
    bool magic = false;
    size_t n;
    while ((n = std::fread(buffer.data(), 1, buffer.size(), f)) > 0) {
        if (total == 0) {
            magic = n >= 0x14 && std::memcmp(buffer.data() + 0x10, "NRO0", 4) == 0;
        }
        sha256ContextUpdate(&sha, buffer.data(), n);
        total += n;
    }
    std::fclose(f);
    unsigned char hash[32];
    sha256ContextGetHash(&sha, hash);
    char text[65];
    for (int i = 0; i < 32; ++i) {
        std::snprintf(text + i * 2, 3, "%02x", hash[i]);
    }
    if (total != release.size) {
        why = Say(T::WhySize);
    } else if (!magic) {
        why = Say(T::WhyNro);
    } else if (!release.sha256.empty() && release.sha256 != text) {
        why = Say(T::WhySum);
    } else {
        return true;
    }
    return false;
}

void Install() {
    const std::string self = SelfPath(), fresh = self + ".new", old = self + ".bak";
    const std::string token = b3release::Setting(ReadFile(WIINX_GAME_PATH("update.ini")), "token");
    Set(UpdatePhase::Downloading, Fill(Say(T::Downloading), {g_release.tag}), 0);
    Network net;
    FILE* f = std::fopen(fresh.c_str(), "wb");
    if (f == nullptr) {
        Set(UpdatePhase::Failed, Say(T::NoWrite));
        return;
    }
    std::setvbuf(f, nullptr, _IOFBF, 1024 * 1024);
    std::string error;
    const long status = Fetch(g_release.assetUrl, token, "Accept: application/octet-stream", IntoFile, f, error);
    const bool written = std::fclose(f) == 0;
    std::string why;
    if (g_cancel.load()) {
        std::remove(fresh.c_str());
        return;
    }
    if (status != 200 || !written) {
        why = status != 200 ? Fill(Say(T::WhyDownload), {std::to_string(status), error}) : Say(T::WhyFull);
    } else if (Matches(fresh, g_release, why)) {
        std::remove(old.c_str());
        if (std::rename(self.c_str(), old.c_str()) != 0 && access(self.c_str(), F_OK) == 0) {
            why = Say(T::WhyOld);
        } else if (std::rename(fresh.c_str(), self.c_str()) != 0) {
            std::rename(old.c_str(), self.c_str());
            why = Say(T::WhyNew);
        }
    }
    fsdevCommitDevice("sdmc");
    char line[200];
    std::snprintf(line, sizeof(line), "[update] install %s: %s", g_release.tag.c_str(), why.empty() ? "ok" : why.c_str());
    SwitchBootLogExternal(line);
    if (why.empty()) {
        Set(UpdatePhase::Installed, Fill(Say(T::Installed), {g_release.tag}));
    } else {
        std::remove(fresh.c_str());
        Set(UpdatePhase::Failed, Fill(Say(T::UpdateFailed), {why}));
    }
}

// false while the last one is still running
template <typename F>
bool Start(F work) {
    if (g_busy.load()) {
        return false;
    }
    if (g_worker.joinable()) {
        g_worker.join();
    }
    g_cancel.store(false);
    g_busy.store(true);
    g_worker = std::thread([work] {
        work();
        g_busy.store(false);
    });
    return true;
}

void Show(UpdatePhase phase, const std::string& message) {
    std::lock_guard<std::mutex> held(g_lock);
    g_status = {phase, message, -1};
}

}  // namespace

void UpdateCheck(const char* currentVersion) {
    const std::string current = currentVersion;
    Show(UpdatePhase::Checking, Say(T::Checking));
    if (!Start([current] { Check(current); })) {
        Show(UpdatePhase::Failed, Say(T::StillChecking));
    }
}

void UpdateInstall() {
    Show(UpdatePhase::Downloading, Say(T::Preparing));
    if (!Start([] { Install(); })) {
        Show(UpdatePhase::Failed, Say(T::StillBusy));
    }
}

void UpdateCancel() {
    g_cancel.store(true);
    Show(UpdatePhase::Idle, "");
}

// before the menu goes: give a download that is stopping time to tidy up
void UpdateFinish() {
    g_cancel.store(true);
    for (int i = 0; i < 300 && g_busy.load(); ++i) {
        svcSleepThread(10'000'000);
    }
    if (!g_busy.load() && g_worker.joinable()) {
        g_worker.join();
    }
}

UpdateStatus UpdateGet() {
    std::lock_guard<std::mutex> held(g_lock);
    return g_status;
}

bool UpdateRelaunch() {
    if (!envHasNextLoad()) {
        return false;
    }
    const std::string self = SelfPath();
    const std::string arguments = "\"" + self + "\"";
    return R_SUCCEEDED(envSetNextLoad(self.c_str(), arguments.c_str()));
}

}  // namespace b3

#endif
