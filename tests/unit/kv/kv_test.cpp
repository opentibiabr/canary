/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2023 OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "kv/kv.hpp"
#include "utils/tools.hpp"
#include "injection_fixture.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <functional>
	#include <map>
	#include <optional>
	#include <string>
	#include <utility>
	#include <vector>
#endif

class KVTest : public ::testing::Test {
public:
	InjectionFixture &fixture() {
		return fixture_;
	}

private:
	InjectionFixture fixture_ {};
};

TEST_F(KVTest, SetAndGetIntegerValue) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("keyInt", 42);
	ASSERT_TRUE(kv.get("keyInt").has_value());
	EXPECT_EQ(42, kv.get("keyInt")->get<int>());
}

TEST_F(KVTest, SetAndGetBooleanValue) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("keyBool", true);
	ASSERT_TRUE(kv.get("keyBool").has_value());
	EXPECT_TRUE(kv.get("keyBool")->get<bool>());
}

TEST_F(KVTest, SetAndGetStringValue) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("keyString", std::string("hello"));
	ASSERT_TRUE(kv.get("keyString").has_value());
	EXPECT_EQ(std::string("hello"), kv.get("keyString")->get<std::string>());
}

TEST_F(KVTest, SetAndGetDoubleValue) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("keyDouble", 3.14);
	ASSERT_TRUE(kv.get("keyDouble").has_value());
	EXPECT_DOUBLE_EQ(3.14, kv.get("keyDouble")->get<double>());
}

TEST_F(KVTest, OverwriteExistingKey) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("keyInt", 42);
	kv.set("keyInt", 43);
	ASSERT_TRUE(kv.get("keyInt").has_value());
	EXPECT_EQ(43, kv.get("keyInt")->get<int>());
}

TEST_F(KVTest, MultipleKeyValuePairs) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("key1", 1);
	kv.set("key2", 2);
	kv.set("key3", 3);
	ASSERT_TRUE(kv.get("key1").has_value());
	ASSERT_TRUE(kv.get("key2").has_value());
	ASSERT_TRUE(kv.get("key3").has_value());
	EXPECT_EQ(1, kv.get("key1")->get<int>());
	EXPECT_EQ(2, kv.get("key2")->get<int>());
	EXPECT_EQ(3, kv.get("key3")->get<int>());
}

TEST_F(KVTest, NonExistantKey) {
	auto [kv] = fixture().get<KVStore>();
	EXPECT_FALSE(kv.get("non-existant").has_value());
	EXPECT_FALSE(kv.get("non-existant2").has_value());
}

TEST_F(KVTest, SetAndGetMapTypeValue) {
	auto [kv] = fixture().get<KVStore>();
	ValueWrapper mapValue { { "key1", 1 }, { "key2", 2 } };
	kv.set("keyMap", mapValue);
	ASSERT_TRUE(kv.get("keyMap").has_value());
	EXPECT_EQ(kv.get("keyMap")->get<MapType>(), mapValue.getVariant());
}

TEST_F(KVTest, SetAndGetArrayTypeValue) {
	auto [kv] = fixture().get<KVStore>();
	ValueWrapper arrayValue(ArrayType({ 1, 2, 3 }));
	kv.set("keyArray", arrayValue);
	ASSERT_TRUE(kv.get("keyArray").has_value());
	EXPECT_EQ(kv.get("keyArray")->get<ArrayType>(), arrayValue.getVariant());
}

TEST_F(KVTest, MixedTypesInMapType) {
	auto [kv] = fixture().get<KVStore>();
	ValueWrapper mixedMap { { "keyInt", 1 }, { "keyString", std::string("hello") }, { "keyDouble", 3.14 } };
	kv.set("keyMixedMap", mixedMap);
	ASSERT_TRUE(kv.get("keyMixedMap").has_value());
	EXPECT_EQ(kv.get("keyMixedMap")->get<MapType>(), mixedMap.getVariant());
}

TEST_F(KVTest, NestedMapTypeAndArrayType) {
	auto [kv] = fixture().get<KVStore>();
	ValueWrapper nestedMap { { "keyArray", ValueWrapper { 1, 2 } }, { "keyInnerMap", ValueWrapper { { "key3", 3 } } } };
	kv.set("keyNested", nestedMap);
	ASSERT_TRUE(kv.get("keyNested").has_value());
	EXPECT_EQ(kv.get("keyNested")->get<MapType>(), nestedMap.getVariant());
}

TEST_F(KVTest, ScopedKv) {
	auto [kv] = fixture().get<KVStore>();
	auto scoped = kv.scoped("scope-name");
	scoped->set("key1", 1);
	ASSERT_TRUE(scoped->get("key1").has_value());
	ASSERT_TRUE(kv.get("scope-name.key1").has_value());
	EXPECT_EQ(1, scoped->get("key1")->get<int>());
	EXPECT_EQ(1, kv.get("scope-name.key1")->get<int>());
}

TEST_F(KVTest, NestedScopedKv) {
	auto [kv] = fixture().get<KVStore>();
	auto scoped = kv.scoped("scope-name");
	auto nestedScoped = scoped->scoped("nested-scope-name");
	auto nestedScoped2 = nestedScoped->scoped("nested-scope-name2");
	nestedScoped2->set("key1", 1);
	ASSERT_TRUE(nestedScoped2->get("key1").has_value());
	ASSERT_TRUE(nestedScoped->get("nested-scope-name2.key1").has_value());
	ASSERT_TRUE(scoped->get("nested-scope-name.nested-scope-name2.key1").has_value());
	ASSERT_TRUE(kv.get("scope-name.nested-scope-name.nested-scope-name2.key1").has_value());
	EXPECT_EQ(1, nestedScoped2->get("key1")->get<int>());
	EXPECT_EQ(1, nestedScoped->get("nested-scope-name2.key1")->get<int>());
	EXPECT_EQ(1, scoped->get("nested-scope-name.nested-scope-name2.key1")->get<int>());
	EXPECT_EQ(1, kv.get("scope-name.nested-scope-name.nested-scope-name2.key1")->get<int>());
}

TEST_F(KVTest, RemovingAnElement) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("key1", 1);
	kv.set("key2", 2);
	ASSERT_TRUE(kv.get("key1").has_value());
	ASSERT_TRUE(kv.get("key2").has_value());
	kv.set("key1", ValueWrapper::deleted());
	EXPECT_FALSE(kv.get("key1").has_value());
	ASSERT_TRUE(kv.get("key2").has_value());
	EXPECT_EQ(2, kv.get("key2")->get<int>());
	kv.remove("key2");
	EXPECT_FALSE(kv.get("key2").has_value());
}

TEST_F(KVTest, KeysSkipDeletedEntries) {
	auto [kv] = fixture().get<KVStore>();
	kv.set("key1", 1);
	kv.set("key2", 2);
	kv.remove("key1");
	auto keys = kv.keys();
	EXPECT_FALSE(keys.contains("key1"));
	EXPECT_TRUE(keys.contains("key2"));
}

namespace {
	// A storage outside the server's memory, which counts how often it is asked and may fail to answer.
	class StorageKV final : public KVStore {
	public:
		using KVStore::forgetMissing;
		using KVStore::KVStore;

		std::map<std::string, ValueWrapper> rows;
		bool answers = true;
		int queries = 0;
		// What another thread does after the storage was asked but before the answer arrives.
		std::function<void()> duringLoad;
		// What another thread does before the storage has written a value.
		std::function<void()> duringSave;

	protected:
		std::vector<std::string> loadPrefix(const std::string &prefix) override {
			std::vector<std::string> suffixes;
			for (const auto &[key, value] : rows) {
				if (key.starts_with(prefix)) {
					suffixes.push_back(key.substr(prefix.size()));
				}
			}
			return suffixes;
		}
		std::optional<ValueWrapper> load(const std::string &key, bool &missing) override {
			++queries;
			const auto row = rows.find(key);
			missing = answers && row == rows.end();
			const auto answer = answers && row != rows.end() ? std::optional(row->second) : std::nullopt;
			if (duringLoad) {
				std::exchange(duringLoad, nullptr)();
			}
			return answer;
		}
		bool save(const std::string &key, const ValueWrapper &value) override {
			if (duringSave) {
				std::exchange(duringSave, nullptr)();
			}
			rows.insert_or_assign(key, value);
			return true;
		}
	};
}

TEST(KVStorageTest, AsksOnceForAMissingKey) {
	StorageKV kv(g_logger());
	EXPECT_FALSE(kv.get("missing").has_value());
	EXPECT_FALSE(kv.get("missing").has_value());
	EXPECT_EQ(1, kv.queries);

	kv.set("missing", 42);
	ASSERT_TRUE(kv.get("missing").has_value());
	EXPECT_EQ(42, kv.get("missing")->get<int>());
}

TEST(KVStorageTest, AsksAgainAfterTheStorageFailedToAnswer) {
	StorageKV kv(g_logger());
	kv.rows.emplace("key", 42);
	kv.answers = false;
	EXPECT_FALSE(kv.get("key").has_value());

	kv.answers = true;
	EXPECT_TRUE(kv.get("key").has_value());
}

TEST(KVStorageTest, FindsAKeyAddedToTheStorageFromOutside) {
	StorageKV kv(g_logger());
	EXPECT_FALSE(kv.get("forced").has_value());
	EXPECT_FALSE(kv.get("saved").has_value());
	kv.rows.emplace("forced", 1);
	kv.rows.emplace("saved", 2);

	EXPECT_TRUE(kv.get("forced", true).has_value());
	kv.forgetMissing();
	EXPECT_TRUE(kv.get("saved").has_value());
}

TEST(KVStorageTest, FindsAKeyWrittenWhileItWasLookedUp) {
	StorageKV kv(g_logger());
	kv.duringLoad = [&kv] {
		kv.set("key", 42);
		kv.flush();
	};
	EXPECT_FALSE(kv.get("key").has_value());

	EXPECT_TRUE(kv.get("key").has_value());
}

TEST(KVStorageTest, FindsAKeyLookedUpWhileItWasWritten) {
	StorageKV kv(g_logger());
	kv.set("key", 42);
	kv.duringSave = [&kv] {
		EXPECT_FALSE(kv.get("key").has_value());
	};
	kv.flush();

	EXPECT_TRUE(kv.get("key").has_value());
}

TEST(KVStorageTest, FindsAKeyAddedFromOutsideWhileItWasLookedUp) {
	StorageKV kv(g_logger());
	kv.duringLoad = [&kv] {
		kv.rows.emplace("key", 42);
		kv.forgetMissing();
	};
	EXPECT_FALSE(kv.get("key").has_value());

	EXPECT_TRUE(kv.get("key").has_value());
}

TEST(KVStorageTest, FindsEveryListedKey) {
	StorageKV kv(g_logger());
	EXPECT_FALSE(kv.get("scope.key").has_value());
	kv.rows.emplace("scope.key", 42);

	EXPECT_TRUE(kv.keys("scope.").contains("key"));
	EXPECT_TRUE(kv.get("scope.key").has_value());
}

TEST(KVStorageTest, KeepsAFlushedValueWhenTheStoreFillsUp) {
	StorageKV kv(g_logger());
	kv.set("flushed", 42);
	kv.flush();
	for (size_t key = 0; key <= KVStore::MAX_SIZE; ++key) {
		kv.set(std::to_string(key), 1);
	}

	ASSERT_TRUE(kv.get("flushed").has_value());
	EXPECT_EQ(42, kv.get("flushed")->get<int>());
}
