#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "Factories.h"
#include "Layering.h"

namespace fs = std::filesystem;

namespace {

// Factory scope: element factories, tags, themed(), and every
// examples/*/src/widgets.
constexpr const char* kScopeDirs[] = {
  "packages/glim-toolkit/include/glim/toolkit/elements",
  "packages/glim-toolkit/include/glim/toolkit/tags",
};
// Composition scope: toolkit elements, and every examples/*/src.
constexpr const char* kTreeDirs[] = {
  "packages/glim-toolkit/include/glim/toolkit/elements",
};
constexpr const char* kScopeFiles[] = {
  "packages/glim-toolkit/include/glim/toolkit/theme/Themed.h",
};
constexpr const char* kAllowlist = "tools/glim-lint/allowlist.txt";

std::string slurp(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + p.string());
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

bool isSource(const fs::path& p) {
  const auto ext = p.extension();
  return ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".c" || ext == ".mm" ||
         ext == ".m";
}

// Sources under `dir`, recursively, sorted.
std::vector<fs::path> sources(const fs::path& dir) {
  std::vector<fs::path> files;
  for (const auto& e : fs::recursive_directory_iterator(dir))
    if (e.is_regular_file() && isSource(e.path())) files.push_back(e.path());
  std::sort(files.begin(), files.end());
  return files;
}

// Every examples/*/<sub> directory, sorted.
std::vector<fs::path> exampleDirs(const fs::path& root, const char* sub) {
  std::vector<fs::path> dirs;
  for (const auto& e : fs::directory_iterator(root / "examples"))
    if (e.is_directory() && fs::is_directory(e.path() / sub)) dirs.push_back(e.path() / sub);
  std::sort(dirs.begin(), dirs.end());
  return dirs;
}

std::vector<fs::path> scopedFiles(const fs::path& root) {
  std::vector<fs::path> files;
  for (const char* d : kScopeDirs) {
    std::vector<fs::path> dir;
    for (const auto& e : fs::directory_iterator(root / d))
      if (e.path().extension() == ".h") dir.push_back(e.path());
    std::sort(dir.begin(), dir.end());
    files.insert(files.end(), dir.begin(), dir.end());
  }
  for (const fs::path& d : exampleDirs(root, "src/widgets"))
    for (const fs::path& f : sources(d))
      if (f.extension() == ".h") files.push_back(f);
  for (const char* f : kScopeFiles) files.push_back(root / f);
  return files;
}

std::vector<fs::path> treeFiles(const fs::path& root) {
  std::vector<fs::path> dirs;
  for (const char* d : kTreeDirs) dirs.push_back(root / d);
  for (const fs::path& d : exampleDirs(root, "src")) dirs.push_back(d);
  std::vector<fs::path> files;
  for (const fs::path& d : dirs)
    for (const fs::path& f : sources(d))
      if (f.extension() == ".h" || f.extension() == ".cpp") files.push_back(f);
  std::sort(files.begin(), files.end());
  return files;
}

// Platform budget scope: every packages/glim-toolkit* package.
std::vector<fs::path> toolkitFiles(const fs::path& root) {
  std::vector<fs::path> files;
  for (const auto& e : fs::directory_iterator(root / "packages"))
    if (e.is_directory() && e.path().filename().string().starts_with("glim-toolkit"))
      for (const fs::path& f : sources(e.path())) files.push_back(f);
  std::sort(files.begin(), files.end());
  return files;
}

std::vector<glimlint::Finding> exampleFindings(const fs::path& f, const std::string& src) {
  std::vector<glimlint::Finding> out = glimlint::checkExampleLayering(f.generic_string(), src);
  if (!glimlint::isPlatformSeam(f.generic_string()))
    for (glimlint::Finding& x : glimlint::checkPlatformMacros(f.generic_string(), src))
      out.push_back(std::move(x));
  std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
    return a.line < b.line;
  });
  return out;
}

// "rule path" lines; '#' starts a comment. Value: matched yet.
std::map<std::string, bool> readAllowlist(const fs::path& p) {
  std::map<std::string, bool> entries;
  std::istringstream in(slurp(p));
  for (std::string line; std::getline(in, line);) {
    line = line.substr(0, line.find('#'));
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    if (!line.empty()) entries.emplace(line, false);
  }
  return entries;
}

void print(const glimlint::Finding& x) {
  std::cout << x.file << ":" << x.line << ": " << x.message;
  if (!x.rule.empty()) std::cout << " [" << x.rule << "]";
  std::cout << "\n";
}

}  // namespace

// glim-lint [--root DIR] [FILE...]
// No files: lint the repo under DIR (default "."), with the layering
// allowlist. Files: run every rule on them, without the allowlist.
int main(int argc, char** argv) {
  try {
    fs::path root = ".";
    std::vector<fs::path> files;
    for (int i = 1; i < argc; ++i) {
      std::string a = argv[i];
      if (a == "--root" && i + 1 < argc)
        root = argv[++i];
      else
        files.emplace_back(a);
    }
    const bool repo = files.empty();
    if (repo) files = scopedFiles(root);
    std::vector<fs::path> trees = repo ? treeFiles(root) : files;

    int factories = 0;
    int bad = 0;
    for (const fs::path& f : files) {
      glimlint::FactoryReport r = glimlint::checkFactories(f.string(), slurp(f));
      factories += r.factories;
      for (const glimlint::Finding& x : r.findings) {
        print(x);
        ++bad;
      }
    }
    for (const fs::path& f : trees) {
      const std::string src = slurp(f);
      for (auto check : {glimlint::checkTagLiterals, glimlint::checkTrailingCommas})
        for (const glimlint::Finding& x : check(f.string(), src)) {
          print(x);
          ++bad;
        }
    }

    // Layering: example rules over examples/**, the platform budget over
    // packages/glim-toolkit*/**. Findings are keyed "rule path" (relative
    // to root); allowlist entries must still occur, so the list shrinks.
    std::vector<glimlint::Finding> layering;
    if (repo) {
      for (const fs::path& f : sources(root / "examples"))
        for (glimlint::Finding& x : exampleFindings(fs::relative(f, root), slurp(f)))
          layering.push_back(std::move(x));
      for (const fs::path& f : toolkitFiles(root)) {
        const fs::path rel = fs::relative(f, root);
        for (glimlint::Finding& x : glimlint::checkPlatformMacros(rel.generic_string(), slurp(f)))
          layering.push_back(std::move(x));
      }
    } else {
      for (const fs::path& f : files)
        for (glimlint::Finding& x : exampleFindings(f, slurp(f))) layering.push_back(std::move(x));
    }
    std::map<std::string, bool> allowed;
    if (repo) allowed = readAllowlist(root / kAllowlist);
    int allowlisted = 0;
    for (const glimlint::Finding& x : layering) {
      const auto hit = allowed.find(x.rule + " " + x.file);
      if (hit != allowed.end()) {
        hit->second = true;
        ++allowlisted;
        continue;
      }
      print(x);
      ++bad;
    }
    for (const auto& [entry, used] : allowed)
      if (!used) {
        std::cout << kAllowlist << ": stale entry \"" << entry << "\" - remove it\n";
        ++bad;
      }

    if (bad) return 1;
    std::cout << "factories OK: " << factories << " checked\n";
    std::cout << "layering OK: " << allowlisted << " allowlisted findings in " << allowed.size()
              << " entries\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "glim-lint: " << e.what() << "\n";
    return 2;
  }
}
