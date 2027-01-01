/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "map/world_map_build.hpp"

#include "lib/logging/log_with_spd_log.hpp"
#include "map/world_map_text.hpp"

#include <appearances.pb.h>
#include <mbedtls/md.h>

#include <future>
#include <sstream>
#include <system_error>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <atomic>
	#include <chrono>
	#include <cstddef>
	#include <fstream>
	#include <functional>
	#include <map>
	#include <optional>
	#include <random>
	#include <ranges>
	#include <set>
	#include <span>
	#include <string>
	#include <string_view>
	#include <thread>
	#include <utility>
	#include <vector>

	#include <fmt/format.h>
	#include <nlohmann/json.hpp>
#endif

namespace {

	namespace fs = std::filesystem;

	using WorldMapBuild::Result;
	using WorldMapText::Error;

	constexpr std::string_view BUILT_MAP = "otservbr.otbm";
	constexpr std::string_view WORLD_TEXT = "map/world.txt";
	constexpr std::string_view AREAS_TEXT = "map/areas.txt";
	constexpr std::string_view BLOCK_EXTENSION = ".map";
	constexpr std::string_view STATE_SUFFIX = ".state";
	constexpr const char* FINGERPRINT = "fingerprint";
	/// The state of a new map, kept inside the old state while the new map takes the place of the old one.
	constexpr const char* NEXT = "next";

	/// Goes up, together with RECIPE in tools/worldmap, when the same text starts to give other bytes.
	constexpr int RECIPE_VERSION = 2;
	constexpr unsigned MAX_WORKERS = 8;
	constexpr uint16_t COLUMN_START = 0xFF00;
	/// A temporary file of this age belongs to a server that was stopped while it built.
	constexpr std::chrono::hours ABANDONED { 1 };
	constexpr size_t TEMPORARY_DIGITS = 8;

	class Digest {
	public:
		explicit Digest(mbedtls_md_type_t type) {
			mbedtls_md_init(&context);
			const auto* info = mbedtls_md_info_from_type(type);
			if (!info || mbedtls_md_setup(&context, info, 0) != 0 || mbedtls_md_starts(&context) != 0) {
				mbedtls_md_free(&context);
				throw Error("cannot start a digest");
			}
			size = mbedtls_md_get_size(info);
		}

		~Digest() {
			mbedtls_md_free(&context);
		}

		Digest(const Digest &) = delete;
		Digest &operator=(const Digest &) = delete;

		void update(std::string_view data) {
			if (mbedtls_md_update(&context, reinterpret_cast<const unsigned char*>(data.data()), data.size()) != 0) {
				throw Error("cannot calculate a digest");
			}
		}

		[[nodiscard]] std::string finish() {
			std::array<unsigned char, MBEDTLS_MD_MAX_SIZE> hash {};
			if (mbedtls_md_finish(&context, hash.data()) != 0) {
				throw Error("cannot calculate a digest");
			}
			std::string hex;
			for (size_t i = 0; i < size; ++i) {
				fmt::format_to(std::back_inserter(hex), "{:02x}", hash[i]);
			}
			return hex;
		}

	private:
		mbedtls_md_context_t context {};
		size_t size = 0;
	};

	[[nodiscard]] std::string sha256(std::string_view data) {
		Digest digest(MBEDTLS_MD_SHA256);
		digest.update(data);
		return digest.finish();
	}

	/// The name that Git gives to a file with this text.
	[[nodiscard]] std::string textId(std::string_view text) {
		Digest digest(MBEDTLS_MD_SHA1);
		digest.update(fmt::format("blob {}", text.size()));
		digest.update({ "\0", 1 });
		digest.update(text);
		return digest.finish();
	}

	[[nodiscard]] std::string readFile(const fs::path &file) {
		std::ifstream in(file, std::ios::binary);
		std::string data(fs::file_size(file), '\0');
		if (!in.read(data.data(), static_cast<std::streamsize>(data.size()))) {
			throw Error(fmt::format("cannot read {}", file.string()));
		}
		return data;
	}

	/// A text with the line breaks that Git keeps, also when Git for Windows wrote others to the disk.
	[[nodiscard]] std::string readText(const fs::path &file) {
		auto text = readFile(file);
		if (text.find('\r') != std::string::npos) {
			size_t kept = 0;
			for (size_t i = 0; i < text.size(); ++i) {
				if (text[i] != '\r' || i + 1 == text.size() || text[i + 1] != '\n') {
					text[kept++] = text[i];
				}
			}
			text.resize(kept);
		}
		return text;
	}

	[[nodiscard]] std::string fileSha256(const fs::path &file) {
		constexpr size_t CHUNK = 1 << 20;
		std::ifstream in(file, std::ios::binary);
		if (!in) {
			throw Error(fmt::format("cannot read {}", file.string()));
		}
		Digest digest(MBEDTLS_MD_SHA256);
		std::string chunk(CHUNK, '\0');
		while (in) {
			in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
			digest.update({ chunk.data(), static_cast<size_t>(in.gcount()) });
		}
		if (in.bad()) {
			throw Error(fmt::format("cannot read {}", file.string()));
		}
		return digest.finish();
	}

	/// Nanoseconds since 1970, as Python reads them.
	template <typename Clock, typename Duration>
	[[nodiscard]] int64_t unixNanoseconds(std::chrono::time_point<Clock, Duration> time) {
		using std::chrono::duration_cast;
		using std::chrono::nanoseconds;
		if constexpr (requires { Clock::to_sys(time); }) {
			return duration_cast<nanoseconds>(Clock::to_sys(time).time_since_epoch()).count();
		} else {
			// Windows counts from 1601.
			constexpr std::chrono::seconds EPOCH { 11'644'473'600 };
			return duration_cast<nanoseconds>(time.time_since_epoch() - EPOCH).count();
		}
	}

	struct Stamp {
		uintmax_t size = 0;
		int64_t time = 0;

		bool operator==(const Stamp &) const = default;
	};

	[[nodiscard]] std::optional<Stamp> stampOf(const fs::path &file) {
		if (!fs::exists(file)) {
			return std::nullopt;
		}
		return Stamp { fs::file_size(file), unixNanoseconds(fs::last_write_time(file)) };
	}

	/// The name of a file that is removed in the end, when it still has that name.
	struct TemporaryName {
		explicit TemporaryName(fs::path name) :
			path(std::move(name)) { }

		~TemporaryName() {
			std::error_code ignored;
			fs::remove(path, ignored);
		}

		TemporaryName(const TemporaryName &) = delete;
		TemporaryName &operator=(const TemporaryName &) = delete;

		const fs::path path;
	};

	/// Writes a whole file or nothing.
	class ReplacementFile {
	public:
		explicit ReplacementFile(const fs::path &file) :
			target(file), temporary(temporaryName(file)), out(temporary.path, std::ios::binary) { }

		void write(std::string_view data) {
			out.write(data.data(), static_cast<std::streamsize>(data.size()));
		}

		void close() {
			out.close();
			if (!out) {
				throw Error(fmt::format("cannot write {}; is the disk full?", temporary.path.string()));
			}
		}

		/// The size and date of the new file, which it keeps when it takes its place.
		[[nodiscard]] Stamp stamp() const {
			return { fs::file_size(temporary.path), unixNanoseconds(fs::last_write_time(temporary.path)) };
		}

		void replace() const {
			fs::rename(temporary.path, target);
		}

	private:
		[[nodiscard]] static fs::path temporaryName(fs::path file) {
			std::random_device random;
			file += fmt::format(".{:08x}.tmp", random());
			return file;
		}

		fs::path target;
		TemporaryName temporary;
		std::ofstream out; // after the name, so it is closed before the file is removed
	};

	void removeAbandonedFiles(const fs::path &mapFile) {
		// Compared as the system names them: on Windows other files may have names that its code page cannot show.
		auto prefix = mapFile.filename();
		prefix += ".";
		const fs::path suffix(".tmp");
		const auto isDigit = [](auto letter) {
			return (letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f');
		};
		const auto now = fs::file_time_type::clock::now();
		std::error_code error;
		for (fs::directory_iterator entry(mapFile.parent_path(), error), end; !error && entry != end; entry.increment(error)) {
			const auto file = entry->path().filename();
			const auto &name = file.native();
			const auto digits = prefix.native().size();
			if (name.size() != digits + TEMPORARY_DIGITS + suffix.native().size() || !name.starts_with(prefix.native()) || !name.ends_with(suffix.native())) {
				continue;
			}
			std::error_code ignored;
			const auto date = entry->last_write_time(ignored);
			if (!ignored && now - date > ABANDONED && std::all_of(name.begin() + digits, name.begin() + digits + TEMPORARY_DIGITS, isDigit)) {
				fs::remove(entry->path(), ignored);
			}
		}
	}

	using TextIds = std::map<std::string, std::string, std::less<>>;

	/// What the last build, of the server or of tools/worldmap, was made from.
	struct State {
		nlohmann::json json;
		TextIds texts;
		std::string recipe;
		Stamp stamp;
		std::string mapSha256;
		std::string fingerprint;
		bool hasConflicts = false;
	};

	[[nodiscard]] fs::path stateFile(const fs::path &mapFile) {
		auto file = mapFile;
		file += STATE_SUFFIX;
		return file;
	}

	[[nodiscard]] State readState(nlohmann::json json) {
		State state;
		state.json = std::move(json);
		const auto &output = state.json.at("outputs").at(BUILT_MAP);
		output.at(0).get_to(state.stamp.size);
		output.at(1).get_to(state.stamp.time);
		output.at(2).get_to(state.mapSha256);
		state.json.at("files").get_to(state.texts);
		state.json.at("recipe").get_to(state.recipe);
		state.fingerprint = state.json.value(FINGERPRINT, std::string());
		state.hasConflicts = !state.json.value("conflicts", nlohmann::json::array()).empty();
		return state;
	}

	/// Whether the map on disk is the one that the state describes.
	[[nodiscard]] bool describes(const State &state, const fs::path &mapFile, const Stamp &stamp) {
		return state.stamp == stamp || (state.stamp.size == stamp.size && state.mapSha256 == fileSha256(mapFile));
	}

	void saveState(const fs::path &mapFile, const nlohmann::json &state) {
		ReplacementFile file(stateFile(mapFile));
		file.write(state.dump());
		file.close();
		file.replace();
	}

	/// Takes `tried` back, unless another program has saved its own state since.
	void undoState(const fs::path &mapFile, const nlohmann::json &tried, const nlohmann::json &old) {
		if (readFile(stateFile(mapFile)) == tried.dump()) {
			saveState(mapFile, old);
		}
	}

	[[nodiscard]] std::optional<State> loadState(const fs::path &mapFile, const std::optional<Stamp> &stamp) {
		std::ifstream in(stateFile(mapFile), std::ios::binary);
		if (!in) {
			return std::nullopt;
		}
		try {
			auto json = nlohmann::json::parse(in);
			in.close(); // Windows does not replace a file that is open
			if (const auto next = json.find(NEXT); next != json.end()) {
				// The last build was stopped near its end. Only the map tells if it had already replaced the old one.
				auto state = readState(*next);
				json.erase(next);
				if (stamp && describes(state, mapFile, *stamp)) {
					// Before an editor changes the map, when nothing could tell this any more.
					saveState(mapFile, state.json);
					return state;
				}
			}
			return readState(std::move(json));
		} catch (const nlohmann::json::exception &) {
			return std::nullopt; // a damaged state says nothing about the map
		}
	}

	[[nodiscard]] nlohmann::json outputState(const Stamp &stamp, const std::string &digest) {
		return { { std::string(BUILT_MAP), nlohmann::json::array({ stamp.size, stamp.time, digest }) } };
	}

	struct TextFile {
		WorldMapText::Origin origin;
		std::string path;
		Stamp stamp;
	};

	/// The blocks of the text in the order of their names, or nothing when this folder does not have the whole text.
	[[nodiscard]] std::optional<std::vector<TextFile>> findText(const fs::path &world) {
		if (!fs::exists(world / WORLD_TEXT)) {
			return std::nullopt;
		}

		std::vector<TextFile> files;
		std::set<std::string, std::less<>> places;
		// At every depth, because a block that was moved to another folder would be missing in the map without a word.
		for (const auto &block : fs::recursive_directory_iterator(world / "map", fs::directory_options::follow_directory_symlink)) {
			if (block.is_directory()) {
				continue;
			}
			// Not generic_string(), which throws on Windows when the code page does not have a letter of the name.
			const auto name = block.path().lexically_relative(world).generic_u8string();
			std::string path(name.begin(), name.end());
			if (block.path().extension() != BLOCK_EXTENSION) {
				if (path != WORLD_TEXT && path != AREAS_TEXT) {
					// Only said, because the copy that a text editor leaves must not stop the build.
					g_logger().warn("{} is not a file of the world text, so the map does not have what is in it", path);
				}
				continue;
			}
			const auto origin = WorldMapText::blockOrigin(path);
			if (!origin) {
				throw Error(fmt::format("{} is not a file of the world text; delete it or keep it somewhere else", path));
			}
			places.insert(block.path().parent_path().filename().string());
			files.emplace_back(*origin, std::move(path), Stamp { block.file_size(), unixNanoseconds(block.last_write_time()) });
		}

		// A sparse checkout hides places. Their names stay in areas.txt.
		if (const auto areas = world / AREAS_TEXT; fs::exists(areas)) {
			std::istringstream lines(readText(areas));
			std::string missing;
			size_t number = 0;
			for (std::string line; std::getline(lines, line);) {
				++number;
				const auto place = line.substr(0, line.find(' '));
				if (line.empty() || line.starts_with('#') || places.contains(place)) {
					continue;
				}
				if (!WorldMapText::blockOrigin(fmt::format("map/{}/07.map", place))) {
					throw Error(fmt::format("{}:{}: '{}' is not the folder of a place", AREAS_TEXT, number, place));
				}
				missing = place;
			}
			if (!missing.empty()) {
				g_logger().info("The text of the map is not complete here ({} is missing), so the map is not built from it", missing);
				return std::nullopt;
			}
		}
		std::ranges::sort(files, {}, &TextFile::path);
		return files;
	}

	/// Sizes and dates of everything that the build reads. While they stay the same there is no need to read those files.
	[[nodiscard]] std::string fingerprintOf(const fs::path &world, const std::vector<TextFile> &files, const fs::path &appearancesFile) {
		std::string facts = fmt::format("{}\n", RECIPE_VERSION);
		const auto add = [&facts](std::string_view name, const Stamp &stamp) {
			fmt::format_to(std::back_inserter(facts), "{} {} {}\n", name, stamp.size, stamp.time);
		};
		add("appearances", stampOf(appearancesFile).value_or(Stamp {}));
		add(WORLD_TEXT, stampOf(world / WORLD_TEXT).value_or(Stamp {}));
		for (const auto &file : files) {
			add(file.path, file.stamp);
		}
		return sha256(facts);
	}

	[[nodiscard]] std::vector<uint32_t> loadGroundItems(const fs::path &appearancesFile) {
		std::ifstream in(appearancesFile, std::ios::binary);
		Canary::protobuf::appearances::Appearances appearances;
		if (!in || !appearances.ParseFromIstream(&in)) {
			throw Error(fmt::format("cannot read {}", appearancesFile.string()));
		}

		std::vector<uint32_t> ids;
		for (const auto &object : appearances.object()) {
			if (object.has_flags() && object.flags().has_bank()) {
				ids.emplace_back(object.id());
			}
		}
		std::ranges::sort(ids);
		const auto repeated = std::ranges::unique(ids);
		ids.erase(repeated.begin(), repeated.end());
		return ids;
	}

	/// Calls `work` with every index below `count`, in several threads. The first exception reaches the caller.
	void forEachIndex(size_t count, const std::function<void(size_t)> &work) {
		std::atomic_size_t next = 0;
		const auto worker = [&next, &work, count] {
			for (auto index = next++; index < count; index = next++) {
				work(index);
			}
		};

		std::vector<std::future<void>> workers;
		try {
			for (auto left = std::clamp(std::thread::hardware_concurrency(), 1U, MAX_WORKERS); left > 1; --left) {
				workers.emplace_back(std::async(std::launch::async, worker));
			}
		} catch (const std::system_error &error) {
			// Those that started and this one do the work.
			g_logger().debug("The map is built with {} threads, because the system gives no more: {}", workers.size() + 1, error.what());
		}
		worker();
		for (auto &running : workers) {
			running.get();
		}
	}

	[[nodiscard]] TextIds identify(const fs::path &world, const std::vector<TextFile> &files) {
		std::vector<std::string> ids(files.size());
		forEachIndex(files.size(), [&ids, &world, &files](size_t index) {
			ids[index] = textId(readText(world / files[index].path));
		});

		TextIds texts;
		for (size_t i = 0; i < files.size(); ++i) {
			texts.try_emplace(files[i].path, std::move(ids[i]));
		}
		texts.try_emplace(std::string(WORLD_TEXT), textId(readText(world / WORLD_TEXT)));
		return texts;
	}

	struct ColumnFiles {
		uint16_t x = 0;
		uint16_t y = 0;
		std::vector<TextFile> files;
		std::vector<std::string> ids;
		std::string bytes;
		std::string digest;
	};

	[[nodiscard]] std::vector<ColumnFiles> splitColumns(const std::vector<TextFile> &files) {
		std::map<uint32_t, ColumnFiles> columns;
		for (const auto &file : files) {
			const uint16_t x = file.origin.x & COLUMN_START;
			const uint16_t y = file.origin.y & COLUMN_START;
			auto &column = columns[WorldMapText::treeOrder(x, y)];
			column.x = x;
			column.y = y;
			column.files.emplace_back(file);
		}

		std::vector<ColumnFiles> sorted;
		sorted.reserve(columns.size());
		for (auto &column : columns | std::views::values) {
			sorted.emplace_back(std::move(column));
		}
		return sorted;
	}

	void packColumn(ColumnFiles &column, const fs::path &world, std::span<const uint32_t> groundItems) {
		std::vector<WorldMapText::Block> blocks;
		blocks.reserve(column.files.size());
		for (const auto &file : column.files) {
			// The state has to name the text that was packed, even if somebody saved the file a moment ago.
			auto text = readText(world / file.path);
			column.ids.emplace_back(textId(text));
			blocks.emplace_back(file.origin, file.path, std::move(text));
		}
		column.bytes = WorldMapText::packColumn(blocks, groundItems);
		column.digest = sha256(column.bytes);
	}

	/// `before` is the map that the caller found safe to replace, if there was one.
	[[nodiscard]] Result build(const fs::path &mapFile, const std::vector<TextFile> &files, std::span<const uint32_t> groundItems, const std::string &recipe, const std::string &fingerprint, const std::optional<Stamp> &before, const nlohmann::json &oldState) {
		const auto started = std::chrono::steady_clock::now();
		const auto world = mapFile.parent_path();
		g_logger().info("Building {} from its text, which takes a few seconds and only happens when the text changed", mapFile.string());

		removeAbandonedFiles(mapFile);
		const auto worldText = readText(world / WORLD_TEXT);
		const auto [header, trailer] = WorldMapText::packWorld(worldText);
		auto columns = splitColumns(files);
		std::vector<std::packaged_task<void()>> tasks;
		std::vector<std::future<void>> packed; // they bring what goes wrong in a thread to this one
		tasks.reserve(columns.size());
		packed.reserve(columns.size());
		for (auto &column : columns) {
			tasks.emplace_back([&column, &world, groundItems] {
				packColumn(column, world, groundItems);
			});
			packed.emplace_back(tasks.back().get_future());
		}
		// Declared after what it uses: it waits for its threads when the function is left, also by an exception.
		const auto packing = std::async(std::launch::async, [&tasks] {
			forEachIndex(tasks.size(), [&tasks](size_t index) {
				tasks[index]();
			});
		});

		TextIds texts { { std::string(WORLD_TEXT), textId(worldText) } };
		auto columnDigests = nlohmann::json::object();
		ReplacementFile file(mapFile);
		Digest digest(MBEDTLS_MD_SHA256);
		const auto write = [&file, &digest](std::string_view data) {
			file.write(data);
			digest.update(data);
		};
		write(header);
		for (size_t index = 0; index < columns.size(); ++index) {
			packed[index].get();
			auto &column = columns[index];
			write(std::exchange(column.bytes, {}));
			columnDigests[fmt::format("{},{}", column.x, column.y)] = column.digest;
			for (size_t i = 0; i < column.files.size(); ++i) {
				texts.try_emplace(column.files[i].path, column.ids[i]);
			}
		}
		write(trailer);
		file.close();

		const auto mapSha256 = digest.finish();
		nlohmann::json state {
			{ "files", texts },
			{ "columns", columnDigests },
			{ "outputs", outputState(file.stamp(), mapSha256) },
			{ "recipe", recipe },
			{ "conflicts", nlohmann::json::array() },
			{ FINGERPRINT, fingerprint },
		};
		bool replaced = false;
		if (stampOf(mapFile) == before) {
			auto both = oldState;
			both[NEXT] = state;
			saveState(mapFile, both);
			// Looked at again, because an editor may have saved the map in the meantime.
			replaced = stampOf(mapFile) == before;
			if (replaced) {
				try {
					file.replace();
				} catch (const fs::filesystem_error &) {
					undoState(mapFile, both, oldState); // the old map stays, such as on Windows when a program has it open
					throw;
				}
			} else {
				undoState(mapFile, both, oldState);
			}
		}
		if (!replaced) {
			// Another server that shares this folder may have built the same map. The stamp comes first, so a later save does not pass for it.
			const auto found = stampOf(mapFile);
			if (!found || fileSha256(mapFile) != mapSha256) {
				g_logger().warn("{} was saved by another program while the server built it, and was not replaced", mapFile.string());
				return Result::Kept;
			}
			state["outputs"] = outputState(*found, mapSha256);
		}
		saveState(mapFile, state);

		const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
		g_logger().info("Built {} in {:.1f} seconds", mapFile.string(), seconds);
		return Result::Built;
	}

	/// Whether the map has to stay as it is because the text does not have everything that is in it.
	[[nodiscard]] bool mustKeep(const fs::path &mapFile, const Stamp &stamp, std::optional<State> &state) {
		const auto name = mapFile.string();
		if (!state) {
			g_logger().warn("{} was not built from the text in this folder, so changes of the text do not reach it. To use the text, move that file to another folder and start the server again. If it is a map of 'python tools/worldmap build' that you edited, run 'python tools/worldmap import' first", name);
			return true;
		}
		if (state->stamp != stamp) {
			if (!describes(*state, mapFile, stamp)) {
				g_logger().warn("{} has changes that are not in the text yet, so it was not built again. Run 'python tools/worldmap import' to put them in the text", name);
				return true;
			}
			state->json["outputs"] = outputState(stamp, state->mapSha256);
			saveState(mapFile, state->json);
		}
		if (state->hasConflicts) {
			g_logger().warn("{} has changes that were in conflict with the text, so it was not built again. Resolve them and run 'python tools/worldmap build'", name);
			return true;
		}
		return false;
	}

	[[nodiscard]] Result prepareFromText(const fs::path &mapFile, const fs::path &appearancesFile) {
		if (mapFile.filename() != BUILT_MAP) {
			return Result::NoText;
		}
		const auto world = mapFile.parent_path();
		const auto files = findText(world);
		if (!files) {
			return Result::NoText;
		}

		const auto stamp = stampOf(mapFile);
		auto state = loadState(mapFile, stamp);
		if (stamp && mustKeep(mapFile, *stamp, state)) {
			return Result::Kept;
		}

		const auto fingerprint = fingerprintOf(world, *files, appearancesFile);
		if (stamp && state->fingerprint == fingerprint) {
			return Result::Ready;
		}

		const auto groundItems = loadGroundItems(appearancesFile);
		const auto recipe = sha256(fmt::format("{} [{}]", RECIPE_VERSION, fmt::join(groundItems, ", ")));
		if (stamp && state->recipe == recipe && state->texts == identify(world, *files)) {
			state->json[FINGERPRINT] = fingerprint;
			saveState(mapFile, state->json);
			return Result::Ready;
		}
		return build(mapFile, *files, groundItems, recipe, fingerprint, stamp, state ? state->json : nlohmann::json::object());
	}

} // namespace

WorldMapBuild::Result WorldMapBuild::prepare(const std::filesystem::path &mapFile, const std::filesystem::path &appearancesFile) noexcept {
	try {
		return prepareFromText(mapFile, appearancesFile);
	} catch (const std::exception &error) {
		// The file system, the text and the JSON of the state report here.
		g_logger().error("Cannot build {} from its text: {}", mapFile.string(), error.what());
		return Result::Failed;
	}
}
