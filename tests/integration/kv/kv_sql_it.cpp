#include "kv/kv_sql.hpp"

#include "database/database.hpp"
#include "lib/logging/logger.hpp"
#include "test_env.hpp"

#include <gtest/gtest.h>
#include <string>
#include <unordered_set>

TEST(KVSQLTest, ListsKeysWithoutTheirPrefix) {
	auto &db = g_database();
	databaseTest(db, [&db] {
		KVSQL writer(db, g_logger());
		writer.set("kv_test.key", 1);
		writer.set("kv_test.kv_test.key", 1);
		writer.set("kvXtest.other", 1);
		writer.set("kv\\test.key", 1);
		writer.flush();

		KVSQL reader(db, g_logger());
		EXPECT_EQ((std::unordered_set<std::string> { "key", "kv_test.key" }), reader.keys("kv_test."));
		EXPECT_EQ((std::unordered_set<std::string> { "key" }), reader.keys("kv\\test."));
	})();
}
