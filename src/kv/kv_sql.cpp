/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "kv/kv_sql.hpp"

#include "database/database.hpp"
#include "kv/value_wrapper_proto.hpp"
#include "utils/tools.hpp"

#include <kv.pb.h>

KVSQL::KVSQL(Database &db, Logger &logger) :
	KVStore(logger), db(db) { }

std::optional<ValueWrapper> KVSQL::load(const std::string &key, bool &missing) {
	const auto query = fmt::format("SELECT `key_name`, `timestamp`, `value` FROM `kv_store` WHERE `key_name` = {}", db.escapeString(key));
	bool querySucceeded = false;
	const auto result = db.storeQuery(query, querySucceeded);
	if (result == nullptr) {
		missing = querySucceeded;
		return std::nullopt;
	}

	unsigned long size;
	const auto data = result->getStream("value", size);
	if (data == nullptr) {
		return std::nullopt;
	}

	ValueWrapper valueWrapper;
	const auto timestamp = result->getNumber<uint64_t>("timestamp");
	Canary::protobuf::kv::ValueWrapper protoValue;
	if (protoValue.ParseFromArray(data, static_cast<int>(size))) {
		valueWrapper = ProtoSerializable::fromProto(protoValue, timestamp);
		return valueWrapper;
	}
	logger.error("Failed to deserialize value for key {}", key);
	return std::nullopt;
}

std::vector<std::string> KVSQL::loadPrefix(const std::string &prefix /* = ""*/) {
	std::vector<std::string> keys;
	std::string pattern;
	for (const char character : prefix) {
		if (character == '\\' || character == '%' || character == '_') {
			pattern.push_back('\\');
		}
		pattern.push_back(character);
	}
	const std::string keySearch = db.escapeString(pattern + "%");
	const auto query = fmt::format("SELECT `key_name` FROM `kv_store` WHERE `key_name` LIKE {}", keySearch);
	const auto result = db.storeQuery(query);
	if (result == nullptr) {
		return keys;
	}

	do {
		const std::string key = result->getString("key_name");
		// LIKE ignores case, so it also matches keys that do not start with exactly this prefix.
		if (key.starts_with(prefix)) {
			keys.push_back(key.substr(prefix.size()));
		}
	} while (result->next());

	return keys;
}

bool KVSQL::save(const std::string &key, const ValueWrapper &value) {
	auto update = dbUpdate();
	prepareSave(key, value, update);
	return update.execute();
}

bool KVSQL::prepareSave(const std::string &key, const ValueWrapper &value, DBInsert &update) const {
	const auto protoValue = ProtoSerializable::toProto(value);
	std::string data;
	if (!protoValue.SerializeToString(&data)) {
		return false;
	}
	if (value.isDeleted()) {
		const auto query = fmt::format("DELETE FROM `kv_store` WHERE `key_name` = {}", db.escapeString(key));
		return db.executeQuery(query);
	}

	update.addRow(fmt::format("{}, {}, {}", db.escapeString(key), value.getTimestamp(), db.escapeString(data)));
	return true;
}

bool KVSQL::saveAll() {
	forgetMissing();
	auto store = getStore();
	const bool success = DBTransaction::executeWithinTransaction([this, &store]() {
		auto update = dbUpdate();
		if (!std::ranges::all_of(store, [this, &update](const auto &kv) {
				const auto &[key, value] = kv;
				return prepareSave(key, value.first, update);
			})) {
			return false;
		}
		return update.execute();
	});

	if (!success) {
		g_logger().error("[{}] Error occurred saving player", __FUNCTION__);
	}

	return success;
}

DBInsert KVSQL::dbUpdate() {
	auto insert = DBInsert("INSERT INTO `kv_store` (`key_name`, `timestamp`, `value`) VALUES");
	insert.upsert({ "key_name", "timestamp", "value" });
	return insert;
}
