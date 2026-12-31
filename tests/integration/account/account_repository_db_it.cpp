#include "account/account.hpp"
#include "account/account_repository_db.hpp"
#include "enums/account_coins.hpp"
#include "enums/account_errors.hpp"
#include "enums/account_type.hpp"
#include "lib/logging/in_memory_logger.hpp"
#include "test_database.hpp"
#include "test_env.hpp"
#include "utils/tools.hpp"

namespace it_account_repo_db {

	struct TestIds {
		uint32_t id;
		std::string name;
		std::string email;
	};

	inline TestIds getTestIds() {
		static std::atomic<uint32_t> counter { 1 };
		// Use high-resolution clock to avoid collision between parallel processes
		// Mask with 0x3FFFFFFF to ensure positive signed 32-bit integer (max ~1 billion)
		static const uint32_t base = (static_cast<uint32_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count()) & 0x3FFFFFFF) + 10000000;
		auto idx = counter.fetch_add(1);
		uint32_t id = base + idx;
		return { id, fmt::format("test_{}", id), fmt::format("{}@test.com", id) };
	}

	class AccountRepositoryDBTest : public ::testing::Test {
	public:
		static void SetUpTestSuite() {
			logger = &dynamic_cast<InMemoryLogger &>(g_logger());
		}

		static InMemoryLogger* logger;
	};

	InMemoryLogger* AccountRepositoryDBTest::logger = nullptr;

	inline time_t createAccount(Database &db, const TestIds &ids, const std::string &password = "") {
		if (AccountRepositoryDBTest::logger) {
			AccountRepositoryDBTest::logger->logs.clear();
		}
		auto lastDay = getTimeNow() + 11 * 86400 + 3600;
		if (!db.executeQuery(fmt::format("INSERT INTO `accounts` "
		                                 "(`id`, `name`, `email`, `password`, `type`, `premdays`, `lastday`, `premdays_purchased`, `creation`) "
		                                 "VALUES({}, '{}', '{}', '{}', 3, 11, {}, 11, 42183281)",
		                                 ids.id, ids.name, ids.email, password, lastDay))) {
			for (const auto &log : AccountRepositoryDBTest::logger->logs) {
				if (log.level == "error") {
					std::cerr << "DB Error (accounts): " << log.message << std::endl;
				}
			}
			ADD_FAILURE() << "Failed to insert account";
			return lastDay;
		}

		if (!db.executeQuery(fmt::format("INSERT INTO `account_sessions` (`id`, `account_id`, `expires`) "
		                                 "VALUES ('{}', {}, 1337)",
		                                 transformToSHA1(ids.name), ids.id))) {
			for (const auto &log : AccountRepositoryDBTest::logger->logs) {
				if (log.level == "error") {
					std::cerr << "DB Error (account_sessions): " << log.message << std::endl;
				}
			}
			ADD_FAILURE() << "Failed to insert account_sessions";
			return lastDay;
		}

		if (!db.executeQuery(fmt::format("INSERT INTO `players` (`name`, `account_id`, `conditions`, `deletion`) "
		                                 "VALUES ('deleted_{}', {}, '', {})",
		                                 ids.name, ids.id, getTimeNow() + 1))) {
			for (const auto &log : AccountRepositoryDBTest::logger->logs) {
				if (log.level == "error") {
					std::cerr << "DB Error (players): " << log.message << std::endl;
				}
			}
			ADD_FAILURE() << "Failed to insert players";
			return lastDay;
		}

		return lastDay;
	}

	inline void assertAccountLoad(const AccountInfo &acc, const TestIds &ids, time_t expectedLastDay) {
		EXPECT_EQ(ids.id, acc.id);
		EXPECT_EQ(AccountType::ACCOUNT_TYPE_SENIORTUTOR, acc.accountType);
		EXPECT_EQ(11, acc.premiumRemainingDays);
		EXPECT_NEAR(static_cast<double>(acc.premiumLastDay), static_cast<double>(expectedLastDay), 60.0);
		EXPECT_EQ(0u, acc.players.size());
		EXPECT_FALSE(acc.oldProtocol);
		EXPECT_EQ(11, acc.premiumDaysPurchased);
		EXPECT_NEAR(static_cast<double>(acc.creationTime), 42183281.0, 1.0);
	}

	inline void assertSessionLoad(const TestIds &ids, time_t expectedLastDay, int64_t expectedSessionExpires) {
		AccountRepositoryDB accRepo {};
		auto acc = std::make_unique<AccountInfo>();
		ASSERT_TRUE(accRepo.loadBySession(ids.name, acc));
		assertAccountLoad(*acc, ids, expectedLastDay);
		EXPECT_EQ(expectedSessionExpires, acc->sessionExpires);
	}

	TEST_F(AccountRepositoryDBTest, LoadByID) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			auto expectedLastDay = createAccount(db, ids);
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));
			assertAccountLoad(*acc, ids, expectedLastDay);
			EXPECT_EQ(0, acc->sessionExpires);
		})();
	}

	TEST_F(AccountRepositoryDBTest, LoadByEmailOrName) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			auto expectedLastDay = createAccount(db, ids);
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByEmailOrName(false, ids.email, acc));
			assertAccountLoad(*acc, ids, expectedLastDay);
			EXPECT_EQ(0, acc->sessionExpires);
		})();
	}

	TEST_F(AccountRepositoryDBTest, LoadBySession) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			auto expectedLastDay = createAccount(db, ids);
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadBySession(ids.name, acc));
			assertAccountLoad(*acc, ids, expectedLastDay);
			EXPECT_EQ(1337, acc->sessionExpires);
		})();
	}

	TEST_F(AccountRepositoryDBTest, LoadBySessionWithSHA256SessionId) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			auto ids = getTestIds();
			auto expectedLastDay = createAccount(db, ids);
			ASSERT_TRUE(db.executeQuery(fmt::format(
				"UPDATE `account_sessions` SET `id` = {} WHERE `account_id` = {}",
				db.escapeString(transformToSHA256(ids.name)),
				ids.id
			)));
			assertSessionLoad(ids, expectedLastDay, 1337);
		})();
	}

	TEST_F(AccountRepositoryDBTest, LoadBySessionPrefersSHA256SessionId) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			auto ids = getTestIds();
			auto expectedLastDay = createAccount(db, ids);
			ASSERT_TRUE(db.executeQuery(fmt::format(
				"INSERT INTO `account_sessions` (`id`, `account_id`, `expires`) VALUES ({}, {}, 7331)",
				db.escapeString(transformToSHA256(ids.name)),
				ids.id
			)));
			assertSessionLoad(ids, expectedLastDay, 7331);
		})();
	}

	TEST_F(AccountRepositoryDBTest, PremiumDaysPurchasedSync) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));
			// One more hour, so the count of days does not change when the clock ticks during the test.
			acc->premiumLastDay = getTimeNow() + 10 * 86400 + 3600;
			acc->premiumRemainingDays = 10;
			acc->premiumDaysPurchased = 0;
			EXPECT_TRUE(accRepo.save(acc));
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));
			EXPECT_EQ(10, acc->premiumDaysPurchased);
		})();
	}

	TEST_F(AccountRepositoryDBTest, GetPassword) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids, "21298df8a3277357ee55b01df9530b535cf08ec1"));
			std::string password {};
			EXPECT_TRUE(accRepo.getPassword(ids.id, password));
			EXPECT_EQ(std::string { "21298df8a3277357ee55b01df9530b535cf08ec1" }, password);
		})();
	}

	TEST_F(AccountRepositoryDBTest, GetPasswordLogsOnFailure) {
		auto &db = g_database();
		databaseTest(db, [] {
			AccountRepositoryDB accRepo {};
			std::string password {};
			logger->logs.clear();
			EXPECT_FALSE(accRepo.getPassword(891237, password));
			EXPECT_FALSE(logger->logs.empty());
			EXPECT_EQ(std::string { "error" }, logger->logs.back().level);
			EXPECT_EQ(std::string { "Failed to get account:[891237] password!" }, logger->logs.back().message);
		})();
	}

	TEST_F(AccountRepositoryDBTest, Save) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			// We need an account to save, but Save() updates, it doesn't INSERT?
			// The original test set id=1. Save() likely does UPDATE.
			// Let's create account first.
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));

			auto acc = std::make_unique<AccountInfo>();
			acc->id = ids.id;
			acc->accountType = AccountType::ACCOUNT_TYPE_SENIORTUTOR;
			acc->premiumRemainingDays = 10;
			acc->premiumLastDay = getTimeNow() + acc->premiumRemainingDays * 86400 + 3600;
			acc->sessionExpires = 99999999;
			EXPECT_TRUE(accRepo.save(acc));
			auto acc2 = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc2));
			EXPECT_EQ(ids.id, acc2->id);
			EXPECT_EQ(AccountType::ACCOUNT_TYPE_SENIORTUTOR, acc2->accountType);
			EXPECT_EQ(10, acc2->premiumRemainingDays);
			EXPECT_NEAR(static_cast<double>(acc2->premiumLastDay), static_cast<double>(acc->premiumLastDay), 60.0);
			EXPECT_EQ(0, acc2->sessionExpires);
		})();
	}

	TEST_F(AccountRepositoryDBTest, SaveKeepsWhatTheWebsiteChanged) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));

			const auto websiteLastDay = getTimeNow() + 41 * 86400 + 3600;
			ASSERT_TRUE(db.executeQuery(fmt::format("UPDATE `accounts` SET `premdays` = 41, `lastday` = {}, `premdays_purchased` = 41, `house_bid_id` = 7 WHERE `id` = {}", websiteLastDay, ids.id)));

			// Nothing changed in the game: nothing is written.
			EXPECT_TRUE(accRepo.save(acc));
			// Another field changed in the game: only that one is written.
			acc->accountType = AccountType::ACCOUNT_TYPE_GAMEMASTER;
			EXPECT_TRUE(accRepo.save(acc));

			const auto row = db.storeQuery(fmt::format("SELECT `type`, `premdays`, `lastday`, `premdays_purchased`, `house_bid_id` FROM `accounts` WHERE `id` = {}", ids.id));
			ASSERT_TRUE(row);
			EXPECT_EQ(static_cast<uint32_t>(AccountType::ACCOUNT_TYPE_GAMEMASTER), row->getNumber<uint32_t>("type"));
			EXPECT_EQ(41, row->getNumber<uint32_t>("premdays"));
			EXPECT_EQ(websiteLastDay, row->getNumber<time_t>("lastday"));
			EXPECT_EQ(41, row->getNumber<uint32_t>("premdays_purchased"));
			EXPECT_EQ(7, row->getNumber<uint32_t>("house_bid_id"));
		})();
	}

	TEST_F(AccountRepositoryDBTest, SettingTheTypeWritesItOverTheOneOfTheWebsite) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));
			Account acc { ids.id };
			ASSERT_EQ(AccountErrors_t::Ok, acc.load());
			const auto storedType = [&] {
				const auto row = db.storeQuery(fmt::format("SELECT `type` FROM `accounts` WHERE `id` = {}", ids.id));
				return row ? row->getNumber<int32_t>("type") : -1;
			};

			// The loaded type, and the one with the value 0.
			for (const auto type : { acc.getAccountType(), AccountType::ACCOUNT_TYPE_NONE }) {
				ASSERT_TRUE(db.executeQuery(fmt::format("UPDATE `accounts` SET `type` = 5 WHERE `id` = {}", ids.id)));
				acc.setAccountType(type);
				EXPECT_EQ(AccountErrors_t::Ok, acc.save());
				EXPECT_EQ(static_cast<int32_t>(type), storedType());
			}
		})();
	}

	TEST_F(AccountRepositoryDBTest, PremiumDaysAddToTheOnesOfTheWebsite) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));

			const auto websiteLastDay = getTimeNow() + 41 * 86400 + 3600;
			ASSERT_TRUE(db.executeQuery(fmt::format("UPDATE `accounts` SET `lastday` = {}, `premdays_purchased` = 41 WHERE `id` = {}", websiteLastDay, ids.id)));

			ASSERT_TRUE(accRepo.refreshPremium(*acc));
			EXPECT_EQ(41, acc->premiumRemainingDays);
			acc->premiumLastDay += 5 * 86400;
			acc->premiumRemainingDays += 5;
			acc->premiumDaysPurchased += 5;
			EXPECT_TRUE(accRepo.save(acc));

			const auto row = db.storeQuery(fmt::format("SELECT `premdays`, `lastday`, `premdays_purchased` FROM `accounts` WHERE `id` = {}", ids.id));
			ASSERT_TRUE(row);
			EXPECT_EQ(46, row->getNumber<uint32_t>("premdays"));
			EXPECT_EQ(websiteLastDay + 5 * 86400, row->getNumber<time_t>("lastday"));
			EXPECT_EQ(46, row->getNumber<uint32_t>("premdays_purchased"));
		})();
	}

	TEST_F(AccountRepositoryDBTest, TheEndOfThePremiumTimeIsWritten) {
		auto &db = g_database();
		databaseTest(db, [&db] {
			AccountRepositoryDB accRepo {};
			auto ids = getTestIds();
			ASSERT_NO_FATAL_FAILURE(createAccount(db, ids));
			ASSERT_TRUE(db.executeQuery(fmt::format("UPDATE `accounts` SET `premdays` = 5, `lastday` = {} WHERE `id` = {}", getTimeNow() + 5 * 86400 + 3600, ids.id)));
			auto acc = std::make_unique<AccountInfo>();
			ASSERT_TRUE(accRepo.loadByID(ids.id, acc));
			ASSERT_EQ(5, acc->premiumRemainingDays);

			acc->premiumLastDay = 0;
			acc->premiumRemainingDays = 0;
			EXPECT_TRUE(accRepo.save(acc));
			ASSERT_TRUE(accRepo.refreshPremium(*acc));
			EXPECT_EQ(0, acc->premiumLastDay);
			EXPECT_EQ(0, acc->stored.premiumRemainingDays);
		})();
	}

	// Runs `change` while the website has sold 30 coins and did not commit yet. Returns the coins at the end, or -1.
	int64_t coinsAfterASaleOfTheWebsite(uint32_t coins, const std::function<void(AccountRepositoryDB &, uint32_t)> &change) {
		auto &db = g_database();
		const auto ids = getTestIds();
		// Both connections must see the account, so it cannot be inside a transaction of the test.
		createAccount(db, ids);
		EXPECT_TRUE(db.executeQuery(fmt::format("UPDATE `accounts` SET `coins` = {} WHERE `id` = {}", coins, ids.id)));

		Database website;
		EXPECT_TRUE(TestDatabase::connect(website));
		EXPECT_TRUE(website.executeQuery("START TRANSACTION"));
		EXPECT_TRUE(website.executeQuery(fmt::format("UPDATE `accounts` SET `coins` = `coins` + 30 WHERE `id` = {}", ids.id)));

		AccountRepositoryDB accRepo {};
		std::jthread game([&] { change(accRepo, ids.id); });
		// Time for the game to read the balance, which a change that is not atomic would write back later.
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		EXPECT_TRUE(website.executeQuery("COMMIT"));
		game.join();

		const auto row = db.storeQuery(fmt::format("SELECT `coins` FROM `accounts` WHERE `id` = {}", ids.id));
		const auto result = row ? row->getNumber<int64_t>("coins") : -1;
		EXPECT_TRUE(db.executeQuery(fmt::format("DELETE FROM `accounts` WHERE `id` = {}", ids.id)));
		return result;
	}

	TEST_F(AccountRepositoryDBTest, AddCoinsKeepsASaleOfTheWebsite) {
		EXPECT_EQ(45, coinsAfterASaleOfTheWebsite(10, [](AccountRepositoryDB &accRepo, uint32_t id) {
					  EXPECT_TRUE(accRepo.addCoins(id, CoinType::Normal, 5));
				  }));
	}

	TEST_F(AccountRepositoryDBTest, CoinsOfAMissingAccountAreRefused) {
		AccountRepositoryDB accRepo {};
		EXPECT_FALSE(accRepo.addCoins(getTestIds().id, CoinType::Normal, 5));
		EXPECT_EQ(AccountErrors_t::Storage, accRepo.removeCoins(getTestIds().id, CoinType::Normal, 5));
	}

	TEST_F(AccountRepositoryDBTest, RemoveCoinsKeepsASaleOfTheWebsite) {
		// There are enough coins only because of the sale.
		EXPECT_EQ(5, coinsAfterASaleOfTheWebsite(10, [](AccountRepositoryDB &accRepo, uint32_t id) {
					  EXPECT_EQ(AccountErrors_t::Ok, accRepo.removeCoins(id, CoinType::Normal, 35));
				  }));
	}

	TEST_F(AccountRepositoryDBTest, RemoveCoinsRefusesMoreThanThereIs) {
		EXPECT_EQ(40, coinsAfterASaleOfTheWebsite(10, [](AccountRepositoryDB &accRepo, uint32_t id) {
					  EXPECT_EQ(AccountErrors_t::RemoveCoins, accRepo.removeCoins(id, CoinType::Normal, 41));
				  }));
	}

} // namespace it_account_repo_db
