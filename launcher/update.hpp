// New versions, from the project's releases on GitHub: which one is the latest,
// what its package holds, and how it takes the place of the files here. The
// worker that does all this is startUpdate (installer.hpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace launcher {

// One published version. Its address is made here from its name, never taken
// from the answer of the server.
struct Release {
    std::string tag;        // beta-2, v1.0
    std::uint64_t size = 0; // of the package
    std::string sha256;
    std::wstring path() const;  // on github.com
};

constexpr const wchar_t* kReleasesHost = L"api.github.com";
// By the number of the project, not the name of its owner: that name can change,
// and someone else could then take the old one. The list gives the SHA-256 that
// the package must have, so its own address may hold a name.
constexpr const wchar_t* kReleasesPath = L"/repositories/1419783937/releases?per_page=20";

// Whether version `a` came out after `b`: beta-1, beta-2, v1.0-beta.1, v1.0, v1.0.1.
// False when either name is of another kind.
bool newer(const std::string& a, const std::string& b);
// "beta-2" for the player: "beta 2", "bêta 2".
std::string versionName(const std::string& tag, bool french);

// The latest version in GitHub's list that is newer than `current` and has a
// complete package. Throws std::runtime_error when the list is unreadable.
std::optional<Release> newest(const std::string& json, const std::string& current);

// The files of a package, by their path below its outer folder. Throws when it
// is not a complete package or has a name that could reach the player's files.
using PackageFiles = std::map<std::string, std::vector<std::uint8_t>>;
PackageFiles packageFiles(std::span<const std::uint8_t> zip);

// Puts the files in place of the ones in `base`, all of them or none: what they
// replace waits in base/.update until the end, and goes back if one cannot be
// replaced. Files that are not in the package stay. Returns how many changed;
// throws UpdateError with the file that was in the way.
struct UpdateError : std::runtime_error {
    std::filesystem::path file;
    UpdateError(const std::string& what, std::filesystem::path f) : std::runtime_error(what), file(std::move(f)) {}
};
std::size_t replaceFiles(const std::filesystem::path& base, const PackageFiles& files);

// At the start of the launcher: undoes an update that was cut short (power,
// crash) and removes what a finished one left. False while some of it is still
// in use, as the replaced launcher is until its process has ended: call again.
bool cleanUpdate(const std::filesystem::path& base);

} // namespace launcher
