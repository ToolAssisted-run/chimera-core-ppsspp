// The memory stick as an in-memory filesystem (see ram-filesystem.h).
//
// Semantics follow DirectoryFileSystem-with-SIMULATE_FAT32 loosely: paths are
// case-insensitive (FAT), directories must be created one level at a time,
// timestamps are a fixed constant (determinism: the machine has no clock to
// draw them from). The whole tree lives in ordinary guest memory, so
// whole-machine savestates capture and restore it exactly.
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

#include "Common/Serialize/Serializer.h"
#include "Core/FileSystems/FileSystem.h"
#include "Core/HLE/ErrorCodes.h"
#ifdef SHARED_LIBZIP
#include <zip.h>
#else
#include "ext/libzip/zip.h"
#endif

#include "ram-filesystem.h"

/* Why a thing failed is a key of languages/en.json, put inside the caller's
 * text, each of its arguments after a TEXT_INNER (chimera
 * docs/translations.md). TEXT_INNER is a string of its own so the byte after
 * it is never read as more of its hex. */
#define TEXT_INNER "\x1e"

namespace {

// A fixed FAT-ish timestamp: 2017-05-27 12:44:28 UTC, the sandbox epoch.
tm FixedTm() {
	tm t{};
	t.tm_year = 117;
	t.tm_mon = 4;
	t.tm_mday = 27;
	t.tm_hour = 12;
	t.tm_min = 44;
	t.tm_sec = 28;
	return t;
}

std::string UpperKey(std::string_view s) {
	std::string k(s);
	std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return (char)std::toupper(c); });
	return k;
}

// Normalize a PSP-side path to "/A/B" (no trailing slash; "/" for the root).
std::string Normalize(std::string_view in) {
	std::string out = "/";
	size_t i = 0;
	while (i < in.size()) {
		while (i < in.size() && (in[i] == '/' || in[i] == '\\'))
			i++;
		size_t j = i;
		while (j < in.size() && in[j] != '/' && in[j] != '\\')
			j++;
		if (j > i) {
			std::string_view part = in.substr(i, j - i);
			if (part == ".") {
				// stay
			} else if (part == "..") {
				size_t slash = out.rfind('/');
				out = slash == 0 ? "/" : out.substr(0, slash);
			} else {
				if (out.back() != '/')
					out += '/';
				out.append(part);
			}
		}
		i = j;
	}
	return out;
}

std::string ParentOf(const std::string &norm) {
	size_t slash = norm.rfind('/');
	return slash == 0 ? "/" : norm.substr(0, slash);
}

struct Node {
	std::string displayName;  // last path component as first created
	std::string displayPath;  // full normalized path, original case
	bool isDirectory = false;
	std::vector<u8> data;
};

struct OpenEntry {
	std::string key;   // upper-cased normalized path
	unsigned access = 0;
	s64 pos = 0;
	// A truncating open does not erase on a PSP: the file ends where this
	// handle last wrote, and only once it is closed. Until then what was
	// there can be had back by seeking and writing past it, which is how a
	// game installs a file in pieces, opening it "truncating" for each one
	// (LittleBigPlanet's GUI.ARC, chimera#212). PPSSPP's own folder-backed
	// stick does the same (DirectoryFileHandle::needsTrunc_). -1 = no.
	s64 truncTo = -1;
};

// The card itself: like a physical memory stick, its contents survive the
// machine being switched off (PSP_Shutdown destroys the filesystem OBJECT,
// e.g. when a test finishes or the frontend reboots the core for a sync
// setting; the data must not go with it).
std::map<std::string, Node> g_nodes;

class RamFileSystem : public IFileSystem {
public:
	explicit RamFileSystem(IHandleAllocator *hAlloc) : hAlloc_(hAlloc), nodes_(g_nodes) {
		if (!nodes_.count("/")) {
			MkNode("/", "", true);
			// The standard tree the frontend-side CreateSysDirectories would make.
			for (const char *d : { "/PSP", "/PSP/GAME", "/PSP/SAVEDATA", "/PSP/SYSTEM" })
				MkNode(d, d, true);
		}
	}

	void DoState(PointerWrap &p) override {
		// Never used: chimera savestates snapshot the whole guest machine, and
		// this tree is ordinary guest memory. (PPSSPP's own savestates are not
		// part of the chimera reproduction contract.)
		auto s = p.Section("ChimeraRamFS", 1);
		if (!s)
			return;
	}

	std::vector<PSPFileInfo> GetDirListing(std::string_view path, bool *exists) override {
		std::vector<PSPFileInfo> out;
		std::string dir = Normalize(path);
		std::string dirKey = UpperKey(dir);
		auto it = nodes_.find(dirKey);
		if (it == nodes_.end() || !it->second.isDirectory) {
			if (exists)
				*exists = false;
			return out;
		}
		if (exists)
			*exists = true;
		std::string prefix = dirKey == "/" ? "/" : dirKey + "/";
		for (auto &kv : nodes_) {
			if (kv.first.size() <= prefix.size() || kv.first.compare(0, prefix.size(), prefix) != 0)
				continue;
			if (kv.first.find('/', prefix.size()) != std::string::npos)
				continue;  // deeper level
			out.push_back(InfoFor(kv.second));
		}
		return out;
	}

	int OpenFile(std::string filename, FileAccess access, const char *devicename) override {
		std::string norm = Normalize(filename);
		std::string key = UpperKey(norm);
		auto it = nodes_.find(key);
		bool exists = it != nodes_.end();
		if (exists && it->second.isDirectory)
			return SCE_KERNEL_ERROR_ERRNO_FILE_NOT_FOUND;
		if (!exists) {
			if (!(access & FILEACCESS_CREATE))
				return SCE_KERNEL_ERROR_ERRNO_FILE_NOT_FOUND;
			auto parent = nodes_.find(UpperKey(ParentOf(norm)));
			if (parent == nodes_.end() || !parent->second.isDirectory)
				return SCE_KERNEL_ERROR_ERRNO_FILE_NOT_FOUND;
			MkNode(norm, norm, false);
		} else if ((access & FILEACCESS_CREATE) && (access & FILEACCESS_EXCL)) {
			return SCE_KERNEL_ERROR_ERRNO_FILE_ALREADY_EXISTS;
		}
		Node &n = nodes_[key];
		OpenEntry e;
		e.key = key;
		e.access = (unsigned)access;
		if (access & FILEACCESS_TRUNCATE)
			e.truncTo = 0;
		e.pos = (access & FILEACCESS_APPEND) ? (s64)n.data.size() : 0;
		u32 handle = hAlloc_->GetNewHandle();
		open_[handle] = e;
		return (int)handle;
	}

	void CloseFile(u32 handle) override {
		auto it = open_.find(handle);
		if (it != open_.end() && it->second.truncTo != -1) {
			auto n = nodes_.find(it->second.key);
			if (n != nodes_.end())
				n->second.data.resize((size_t)it->second.truncTo);
		}
		hAlloc_->FreeHandle(handle);
		open_.erase(handle);
	}

	size_t ReadFile(u32 handle, u8 *pointer, s64 size) override {
		int ignored;
		return ReadFile(handle, pointer, size, ignored);
	}

	size_t ReadFile(u32 handle, u8 *pointer, s64 size, int &usec) override {
		auto it = open_.find(handle);
		if (it == open_.end() || size < 0)
			return 0;
		Node &n = nodes_[it->second.key];
		s64 length = (s64)n.data.size();
		if (it->second.truncTo != -1 && it->second.truncTo < length)
			length = it->second.truncTo;  // nothing is there yet, as far as a read can tell
		s64 avail = length - it->second.pos;
		if (avail < 0)
			avail = 0;
		s64 take = size < avail ? size : avail;
		if (take > 0)
			memcpy(pointer, n.data.data() + it->second.pos, (size_t)take);
		it->second.pos += take;
		return (size_t)take;
	}

	size_t WriteFile(u32 handle, const u8 *pointer, s64 size) override {
		int ignored;
		return WriteFile(handle, pointer, size, ignored);
	}

	size_t WriteFile(u32 handle, const u8 *pointer, s64 size, int &usec) override {
		auto it = open_.find(handle);
		if (it == open_.end() || size < 0)
			return 0;
		if (!(it->second.access & (FILEACCESS_WRITE | FILEACCESS_APPEND)))
			return 0;
		Node &n = nodes_[it->second.key];
		if (it->second.access & FILEACCESS_APPEND)
			it->second.pos = (s64)n.data.size();
		size_t end = (size_t)(it->second.pos + size);
		if (n.data.size() < end)
			n.data.resize(end);
		memcpy(n.data.data() + it->second.pos, pointer, (size_t)size);
		it->second.pos += size;
		if (it->second.truncTo != -1 && it->second.truncTo < it->second.pos)
			it->second.truncTo = it->second.pos;
		return (size_t)size;
	}

	size_t SeekFile(u32 handle, s64 position, FileMove type) override {
		auto it = open_.find(handle);
		if (it == open_.end())
			return (size_t)-1;
		Node &n = nodes_[it->second.key];
		s64 base = 0;
		switch (type) {
		case FILEMOVE_BEGIN: base = 0; break;
		case FILEMOVE_CURRENT: base = it->second.pos; break;
		case FILEMOVE_END: base = it->second.truncTo != -1 ? it->second.truncTo : (s64)n.data.size(); break;
		}
		s64 np = base + position;
		if (np < 0)
			np = 0;
		it->second.pos = np;
		return (size_t)np;
	}

	PSPFileInfo GetFileInfo(std::string filename) override {
		auto it = nodes_.find(UpperKey(Normalize(filename)));
		if (it == nodes_.end())
			return PSPFileInfo();
		return InfoFor(it->second);
	}

	PSPFileInfo GetFileInfoByHandle(u32 handle) override {
		auto it = open_.find(handle);
		if (it == open_.end())
			return PSPFileInfo();
		return InfoFor(nodes_[it->second.key]);
	}

	bool OwnsHandle(u32 handle) override { return open_.find(handle) != open_.end(); }

	bool MkDir(const std::string &dirname) override {
		std::string norm = Normalize(dirname);
		std::string key = UpperKey(norm);
		if (nodes_.count(key))
			return false;
		auto parent = nodes_.find(UpperKey(ParentOf(norm)));
		if (parent == nodes_.end() || !parent->second.isDirectory)
			return false;
		MkNode(norm, norm, true);
		return true;
	}

	bool RmDir(const std::string &dirname) override {
		std::string key = UpperKey(Normalize(dirname));
		auto it = nodes_.find(key);
		if (it == nodes_.end() || !it->second.isDirectory || key == "/")
			return false;
		// must be empty
		std::string prefix = key + "/";
		for (auto &kv : nodes_)
			if (kv.first.compare(0, prefix.size(), prefix) == 0)
				return false;
		nodes_.erase(it);
		return true;
	}

	// A rename keeps the file in its folder: only the last part of "to" counts,
	// as upstream's folder-backed stick does (DirectoryFileSystem::RenameFile).
	int RenameFile(const std::string &from, const std::string &to) override {
		size_t cut = to.find_last_of("/\\");
		std::string name = cut == std::string::npos ? to : to.substr(cut + 1);
		return MoveFileToPath(from, ParentOf(Normalize(from)) + "/" + name);
	}

	// "to" is a whole path, so the file can go to another folder (the memory
	// stick's rename devctl, 0x02415830, since PPSSPP v2.0).
	int MoveFileToPath(const std::string &from, const std::string &to) override {
		std::string fromKey = UpperKey(Normalize(from));
		std::string toNorm = Normalize(to);
		std::string toKey = UpperKey(toNorm);
		auto it = nodes_.find(fromKey);
		if (it == nodes_.end())
			return -1;
		if (nodes_.count(toKey) && toKey != fromKey)
			return -1;
		auto parent = nodes_.find(UpperKey(ParentOf(toNorm)));
		if (parent == nodes_.end() || !parent->second.isDirectory)
			return -1;
		if (it->second.isDirectory) {
			// move the subtree
			std::string prefix = fromKey + "/";
			std::map<std::string, Node> moved;
			for (auto kv = nodes_.begin(); kv != nodes_.end();) {
				if (kv->first == fromKey || kv->first.compare(0, prefix.size(), prefix) == 0) {
					std::string nk = toKey + kv->first.substr(fromKey.size());
					Node n = kv->second;
					n.displayPath = Normalize(toNorm) + kv->first.substr(fromKey.size());
					if (kv->first == fromKey)
						n.displayName = toNorm.substr(toNorm.rfind('/') + 1);
					moved[nk] = std::move(n);
					kv = nodes_.erase(kv);
				} else {
					++kv;
				}
			}
			for (auto &kv : moved)
				nodes_[kv.first] = std::move(kv.second);
		} else {
			Node n = std::move(it->second);
			n.displayName = toNorm.substr(toNorm.rfind('/') + 1);
			n.displayPath = Normalize(toNorm);
			nodes_.erase(it);
			nodes_[toKey] = std::move(n);
		}
		return 0;
	}

	bool RemoveFile(const std::string &filename) override {
		std::string key = UpperKey(Normalize(filename));
		auto it = nodes_.find(key);
		if (it == nodes_.end() || it->second.isDirectory)
			return false;
		for (auto &kv : open_)
			if (kv.second.key == key)
				return false;  // in use
		nodes_.erase(it);
		return true;
	}

	int Ioctl(u32 handle, u32 cmd, u32 indataPtr, u32 inlen, u32 outdataPtr, u32 outlen, int &usec) override {
		return SCE_KERNEL_ERROR_ERRNO_FUNCTION_NOT_SUPPORTED;
	}

	PSPDevType DevType(u32 handle) override { return PSPDevType::FILE; }

	FileSystemFlags Flags() const override {
		return FileSystemFlags::SIMULATE_FAT32 | FileSystemFlags::CARD;
	}

	u64 FreeDiskSpace(const std::string &path) override {
		// A constant "plenty" (real free space would leak allocation details
		// into the machine). 1GiB, FAT-aligned.
		return 1024ull * 1024 * 1024;
	}

	bool ComputeRecursiveDirSizeIfFast(const std::string &path, int64_t *size) override {
		std::string key = UpperKey(Normalize(path));
		std::string prefix = key == "/" ? "/" : key + "/";
		int64_t total = 0;
		for (auto &kv : nodes_)
			if (kv.first.compare(0, prefix.size(), prefix) == 0 && !kv.second.isDirectory)
				total += (int64_t)kv.second.data.size();
		*size = total;
		return true;
	}

	void Describe(char *buf, size_t size) const override {
		snprintf(buf, size, "RamFS: %d nodes", (int)nodes_.size());
	}

private:
	void MkNode(const std::string &norm, const std::string &display, bool dir) {
		Node n;
		size_t slash = display.rfind('/');
		n.displayName = slash == std::string::npos ? display : display.substr(slash + 1);
		n.displayPath = norm;
		n.isDirectory = dir;
		nodes_[UpperKey(norm)] = std::move(n);
	}

	PSPFileInfo InfoFor(const Node &n) {
		PSPFileInfo info;
		info.name = n.displayName;
		info.size = (s64)n.data.size();
		info.access = n.isDirectory ? 0777 : 0666;
		info.exists = true;
		info.type = n.isDirectory ? FILETYPE_DIRECTORY : FILETYPE_NORMAL;
		info.atime = FixedTm();
		info.ctime = FixedTm();
		info.mtime = FixedTm();
		return info;
	}

	IHandleAllocator *hAlloc_;
	std::map<u32, OpenEntry> open_;
	std::map<std::string, Node> &nodes_;
};

bool IsStandardDir(const std::string &key) {
	return key == "/" || key == "/PSP" || key == "/PSP/GAME" || key == "/PSP/SAVEDATA" || key == "/PSP/SYSTEM";
}

}  // namespace

std::shared_ptr<IFileSystem> Chimera_CreateRamMemstick(IHandleAllocator *hAlloc) {
	return std::make_shared<RamFileSystem>(hAlloc);
}

// ---- savedata export (see ram-filesystem.h) --------------------------------
// The snapshot pairs each file's display path (leading '/' stripped: the
// export names are relative) with its node. Node pointers into g_nodes stay
// valid while nothing runs, and the host only calls this between frames.

namespace {

struct ExportEntry {
	std::string name;
	const Node *node;
};
std::vector<ExportEntry> g_exportSnapshot;

}  // namespace

int32_t Chimera_MemstickExportCount() {
	g_exportSnapshot.clear();
	// std::map iterates in key order, so the listing is deterministic.
	for (auto &kv : g_nodes) {
		if (kv.second.isDirectory)
			continue;
		const std::string &p = kv.second.displayPath;
		g_exportSnapshot.push_back({ p.substr(p.front() == '/' ? 1 : 0), &kv.second });
	}
	return (int32_t)g_exportSnapshot.size();
}

const char *Chimera_MemstickExportName(int32_t index) {
	if (index < 0 || (size_t)index >= g_exportSnapshot.size())
		return nullptr;
	return g_exportSnapshot[(size_t)index].name.c_str();
}

int64_t Chimera_MemstickExportSize(int32_t index) {
	if (index < 0 || (size_t)index >= g_exportSnapshot.size())
		return 0;
	return (int64_t)g_exportSnapshot[(size_t)index].node->data.size();
}

const uint8_t *Chimera_MemstickExportData(int32_t index) {
	if (index < 0 || (size_t)index >= g_exportSnapshot.size())
		return nullptr;
	// An empty file has no buffer; hand back a stable non-null byte so a
	// zero-length read loop still distinguishes "empty" from "gone".
	static const uint8_t empty = 0;
	const auto &data = g_exportSnapshot[(size_t)index].node->data;
	return data.empty() ? &empty : data.data();
}


// ---- seeding (see ram-filesystem.h) ----------------------------------------

namespace {

// The root and the standard tree, as the filesystem's constructor makes them:
// a seed may arrive before the machine has ever created the stick.
void EnsureStandardTree() {
	auto mk = [](const std::string &norm, bool dir) {
		std::string key = UpperKey(norm);
		if (g_nodes.count(key))
			return;
		Node n;
		size_t slash = norm.rfind('/');
		n.displayName = norm == "/" ? "" : norm.substr(slash + 1);
		n.displayPath = norm;
		n.isDirectory = dir;
		g_nodes[key] = std::move(n);
	};
	mk("/", true);
	for (const char *d : { "/PSP", "/PSP/GAME", "/PSP/SAVEDATA", "/PSP/SYSTEM" })
		mk(d, true);
}

// One file at a normalized path, its parents made one level at a time.
void PutFile(const std::string &norm, const uint8_t *data, size_t len) {
	size_t pos = 1;
	while ((pos = norm.find('/', pos)) != std::string::npos) {
		std::string dir = norm.substr(0, pos);
		std::string key = UpperKey(dir);
		if (!g_nodes.count(key)) {
			Node n;
			n.displayName = dir.substr(dir.rfind('/') + 1);
			n.displayPath = dir;
			n.isDirectory = true;
			g_nodes[key] = std::move(n);
		}
		pos++;
	}
	Node f;
	f.displayName = norm.substr(norm.rfind('/') + 1);
	f.displayPath = norm;
	f.isDirectory = false;
	f.data.assign(data, data + len);
	g_nodes[UpperKey(norm)] = std::move(f);
}

}  // namespace

bool Chimera_MemstickSeedZip(const uint8_t *data, size_t len, const char *under, int *files, std::string *err) {
	*files = 0;
	zip_error_t zerr;
	zip_error_init(&zerr);
	zip_source_t *src = zip_source_buffer_create(data, len, 0, &zerr);
	zip_t *z = src ? zip_open_from_source(src, ZIP_RDONLY, &zerr) : nullptr;
	if (!z) {
		*err = std::string("error.zip_not_zip" TEXT_INNER) + zip_error_strerror(&zerr);
		if (src)
			zip_source_free(src);
		zip_error_fini(&zerr);
		return false;
	}
	zip_error_fini(&zerr);
	EnsureStandardTree();
	bool ok = true;
	const zip_int64_t count = zip_get_num_entries(z, 0);
	for (zip_int64_t i = 0; i < count && ok; i++) {
		zip_stat_t st;
		if (zip_stat_index(z, (zip_uint64_t)i, 0, &st) != 0 || !(st.valid & ZIP_STAT_NAME)) {
			*err = "error.zip_entry";
			ok = false;
			break;
		}
		std::string name = st.name;
		std::replace(name.begin(), name.end(), '\\', '/');
		if (name.empty() || name.back() == '/')
			continue;  // a directory entry: the files under it make it
		if (name.front() == '/' || name.find("..") != std::string::npos || name.find(':') != std::string::npos) {
			*err = std::string("error.zip_outside" TEXT_INNER) + std::string(st.name);
			ok = false;
			break;
		}
		const bool onStick = UpperKey(name.substr(0, 4)) == "PSP/";
		const std::string norm = Normalize("/" + (onStick ? name : std::string(under) + name));
		std::vector<uint8_t> bytes((size_t)st.size);
		zip_file_t *zf = zip_fopen_index(z, (zip_uint64_t)i, 0);
		const zip_int64_t got = zf ? zip_fread(zf, bytes.data(), st.size) : -1;
		if (zf)
			zip_fclose(zf);
		if (got != (zip_int64_t)st.size) {
			*err = std::string("error.zip_not_unpacked" TEXT_INNER) + std::string(st.name);
			ok = false;
			break;
		}
		PutFile(norm, bytes.data(), bytes.size());
		(*files)++;
	}
	zip_close(z);
	if (ok && *files == 0) {
		*err = "error.zip_empty";
		ok = false;
	}
	return ok;
}
