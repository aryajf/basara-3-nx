// Sengoku Basara 3 Utage (S3HJ08): the NAND folders IOS has ready before a disc
// game starts (run 3, docs/STATUS.md). On a console ES makes the title's data
// folder when it launches the disc and IOS leaves an empty /tmp at every boot.
// The managed NAND on the SD card had neither: the game's free-space check
// (0x807ED948) asks ISFS_GetUsage for /tmp and its home folder, got ENOENT, and
// gave up on the save before creating any file.
#include "nand_path.h"

#include <filesystem>
#include <iostream>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

// Everything inside `directory`, not the folder itself. Entries are listed
// first: removing while iterating can skip some on the Switch's filesystem.
void EmptyDirectory(const fs::path& directory) {
    std::error_code ec;
    std::vector<fs::path> entries;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        entries.push_back(it->path());
    }
    for (const fs::path& entry : entries) {
        std::error_code entryEc;
        if (fs::is_directory(entry, entryEc)) EmptyDirectory(entry);
        fs::remove(entry, entryEc);
        if (entryEc) {
            std::cerr << "[basara3] nand: cannot remove " << entry.string() << ": "
                      << entryEc.message() << std::endl;
        }
    }
}

bool MakeDirectory(const fs::path& directory) {
    std::error_code ec;
    fs::create_directories(directory, ec);
    std::error_code statEc;
    const bool ready = fs::is_directory(directory, statEc);
    std::cerr << "[basara3] nand: " << directory.string() << (ready ? " ready" : " NOT created: ")
              << (ready ? "" : ec.message()) << std::endl;
    return ready;
}

} // namespace

// From WiinxAfterDataSections (basara3_boot.cpp), before any guest code.
void Basara3PrepareNand() {
    const fs::path root = RuntimeNandPath::DiscoverNandRootPath();
    if (root.empty()) return;

    const fs::path tmp = root / "tmp";
    if (MakeDirectory(tmp)) EmptyDirectory(tmp);
    MakeDirectory(root / "title" / "00010004" / "5333484a" / "data");
}
