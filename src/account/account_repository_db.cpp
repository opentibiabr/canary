/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "account/account_repository_db.hpp"

#include "database/database.hpp"
#include "enums/account_coins.hpp"
#include "enums/account_errors.hpp"
#include "utils/definitions.hpp"
#include "utils/tools.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <string>
	#include <vector>
	#include <fmt/format.h>
	#include <fmt/ranges.h>
#endif

namespace {
	void readPremium(const DBResult &row, AccountInfo &acc) {
		const auto now = getTimeNow();
		acc.premiumLastDay = row.getNumber<time_t>("lastday");
		acc.premiumDaysPurchased = row.getNumber<uint32_t>("premdays_purchased");
		acc.premiumRemainingDays = acc.premiumLastDay > now ? (acc.premiumLastDay - now) / 86400 : 0;

		acc.stored.premiumLastDay = acc.premiumLastDay;
		acc.stored.premiumDaysPurchased = acc.premiumDaysPurchased;
		// The column can be older than `lastday`. The next save corrects it.
		acc.stored.premiumRemainingDays = row.getNumber<uint32_t>("premdays");
	}
}

AccountRepositoryDB::AccountRepositoryDB() {
	coinTypeToColumn = {
		{ CoinType::Normal, "coins" },
		{ CoinType::Tournament, "coins_tournament" },
		{ CoinType::Transferable, "coins_transferable" }
	};
}

bool AccountRepositoryDB::loadByID(const uint32_t &id, std::unique_ptr<AccountInfo> &acc) {
	auto query = fmt::format("SELECT `id`, `type`, `premdays`, `lastday`, `creation`, `premdays_purchased`, 0 AS `expires` FROM `accounts` WHERE `id` = {}", id);
	return load(query, acc);
};

bool AccountRepositoryDB::loadByEmailOrName(bool oldProtocol, const std::string &emailOrName, std::unique_ptr<AccountInfo> &acc) {
	auto identifier = oldProtocol ? "name" : "email";
	auto query = fmt::format("SELECT `id`, `type`, `premdays`, `lastday`, `creation`, `premdays_purchased`, 0 AS `expires` FROM `accounts` WHERE `{}` = {}", identifier, g_database().escapeString(emailOrName));
	return load(query, acc);
};

bool AccountRepositoryDB::loadBySession(const std::string &sessionKey, std::unique_ptr<AccountInfo> &acc) {
	const auto escapedSessionId = g_database().escapeString(transformToSHA256(sessionKey));
	const auto escapedLegacySessionId = g_database().escapeString(transformToSHA1(sessionKey));
	auto query = fmt::format(
		"SELECT `accounts`.`id`, `type`, `premdays`, `lastday`, `creation`, `premdays_purchased`, `account_sessions`.`expires` "
		"FROM `accounts` "
		"INNER JOIN `account_sessions` ON `account_sessions`.`account_id` = `accounts`.`id` "
		"WHERE `account_sessions`.`id` IN ({}, {}) "
		"ORDER BY CASE `account_sessions`.`id` WHEN {} THEN 0 ELSE 1 END LIMIT 1",
		escapedSessionId,
		escapedLegacySessionId,
		escapedSessionId
	);
	return load(query, acc);
};

bool AccountRepositoryDB::save(const std::unique_ptr<AccountInfo> &accInfo) {
	const auto &stored = accInfo->stored;
	std::vector<std::string> changes;
	if (accInfo->accountType != stored.accountType) {
		changes.emplace_back(fmt::format("`type` = {}", accInfo->accountType));
	}
	if (accInfo->premiumLastDay != stored.premiumLastDay) {
		changes.emplace_back(fmt::format("`lastday` = {}", accInfo->premiumLastDay));
	}
	if (accInfo->premiumLastDay != stored.premiumLastDay || accInfo->premiumRemainingDays != stored.premiumRemainingDays) {
		// `premdays` is `lastday` counted in days. When this process did not change `lastday`, the one of the row counts.
		const auto lastDay = accInfo->premiumLastDay != stored.premiumLastDay ? std::to_string(accInfo->premiumLastDay) : "`lastday`";
		changes.emplace_back(fmt::format("`premdays` = IF({0} > {1}, FLOOR(({0} - {1}) / 86400), 0)", lastDay, getTimeNow()));
	}
	if (accInfo->creationTime != stored.creationTime) {
		changes.emplace_back(fmt::format("`creation` = {}", accInfo->creationTime));
	}
	if (accInfo->premiumDaysPurchased != stored.premiumDaysPurchased) {
		changes.emplace_back(fmt::format("`premdays_purchased` = {}", accInfo->premiumDaysPurchased));
	}
	if (accInfo->houseBidId != stored.houseBidId) {
		changes.emplace_back(fmt::format("`house_bid_id` = {}", accInfo->houseBidId));
	}

	if (changes.empty()) {
		return true;
	}

	if (!g_database().executeQuery(fmt::format("UPDATE `accounts` SET {} WHERE `id` = {}", fmt::join(changes, ", "), accInfo->id))) {
		g_logger().error("Failed to save account:[{}]", accInfo->id);
		return false;
	}

	accInfo->markStored();
	return true;
};

bool AccountRepositoryDB::refreshPremium(AccountInfo &acc) {
	const auto result = g_database().storeQuery(fmt::format("SELECT `premdays`, `lastday`, `premdays_purchased` FROM `accounts` WHERE `id` = {} FOR UPDATE", acc.id));
	if (!result) {
		return false;
	}

	readPremium(*result, acc);
	return true;
}

bool AccountRepositoryDB::getCharacterByAccountIdAndName(const uint32_t &id, const std::string &name) {
	auto result = g_database().storeQuery(fmt::format("SELECT `id` FROM `players` WHERE `account_id` = {} AND `name` = {}", id, g_database().escapeString(name)));
	if (!result) {
		g_logger().error("Failed to get character: [{}] from account: [{}]!", name, id);
		return false;
	}

	return result->countResults() == 1;
}

bool AccountRepositoryDB::getPassword(const uint32_t &id, std::string &password) {
	auto result = g_database().storeQuery(fmt::format("SELECT `password` FROM `accounts` WHERE `id` = {}", id));
	if (!result) {
		g_logger().error("Failed to get account:[{}] password!", id);
		return false;
	}

	password = result->getString("password");
	return true;
};

bool AccountRepositoryDB::getCoins(const uint32_t &id, CoinType coinType, uint32_t &coins) {
	auto it = coinTypeToColumn.find(coinType);
	if (it == coinTypeToColumn.end()) {
		g_logger().error("[{}] invalid coin type:[{}]", __FUNCTION__, coinType);
		return false;
	}

	auto column = it->second;

	const auto result = g_database().storeQuery(fmt::format(
		"SELECT `{}` FROM `accounts` WHERE `id` = {}",
		column,
		id
	));

	if (!result) {
		return false;
	}

	coins = result->getNumber<uint32_t>(column);

	return true;
};

bool AccountRepositoryDB::addCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) {
	const auto error = changeCoins(id, coinType, [amount](int64_t coins) { return coins + amount; });
	if (error != AccountErrors_t::Ok) {
		g_logger().error("Error adding [{}] coins to account[{}]", amount, id);
	}
	return error == AccountErrors_t::Ok;
}

AccountErrors_t AccountRepositoryDB::removeCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) {
	return changeCoins(id, coinType, [amount](int64_t coins) { return coins - amount; });
}

AccountErrors_t AccountRepositoryDB::changeCoins(uint32_t id, CoinType coinType, const std::function<int64_t(int64_t)> &newBalance) {
	using enum AccountErrors_t;

	const auto it = coinTypeToColumn.find(coinType);
	if (it == coinTypeToColumn.end()) {
		g_logger().error("[{}]: invalid coin type:[{}]", __FUNCTION__, coinType);
		return Storage;
	}

	const auto &column = it->second;
	AccountErrors_t result = Storage;
	// The row stays locked from the read to the change, so nobody else changes the coins in between. The new balance is
	// written, not the difference, because a query is sent again when the connection is lost.
	const bool success = DBTransaction::executeWithinTransactionRollbackOnFailure([&] {
		const auto row = g_database().storeQuery(fmt::format("SELECT `{}` FROM `accounts` WHERE `id` = {} FOR UPDATE", column, id));
		if (!row) {
			return false;
		}

		const auto coins = row->getNumber<uint32_t>(column);
		const auto balance = newBalance(coins);
		if (balance < 0) {
			g_logger().info("Account doesn't have enough coins! current[{}], remove:[{}]", coins, coins - balance);
			result = RemoveCoins;
			return false;
		}
		if (balance > std::numeric_limits<uint32_t>::max()) {
			return false;
		}

		return g_database().executeQuery(fmt::format("UPDATE `accounts` SET `{}` = {} WHERE `id` = {}", column, balance, id));
	});

	return success ? Ok : result;
}

AccountErrors_t AccountRepositoryDB::removeCoins(
	const uint32_t &id,
	CoinType primaryType,
	CoinType secondaryType,
	const uint32_t &amount,
	const std::string &detail,
	uint32_t &primaryCoinsRemoved,
	uint32_t &secondaryCoinsRemoved
) {
	using enum AccountErrors_t;

	primaryCoinsRemoved = 0;
	secondaryCoinsRemoved = 0;

	const auto primaryColumn = coinTypeToColumn.find(primaryType);
	const auto secondaryColumn = coinTypeToColumn.find(secondaryType);
	if (primaryColumn == coinTypeToColumn.end() || secondaryColumn == coinTypeToColumn.end()) {
		g_logger().error("[{}]: invalid coin types primary:[{}], secondary:[{}]", __FUNCTION__, primaryType, secondaryType);
		return Storage;
	}
	if (primaryType == secondaryType) {
		g_logger().error("[{}]: primary and secondary coin types must be distinct. type:[{}]", __FUNCTION__, primaryType);
		return Storage;
	}

	AccountErrors_t result = Storage;
	const bool success = DBTransaction::executeWithinTransactionRollbackOnFailure([&]() {
		const auto accountCoins = g_database().storeQuery(fmt::format(
			"SELECT `{}`, `{}` FROM `accounts` WHERE `id` = {} FOR UPDATE",
			primaryColumn->second,
			secondaryColumn->second,
			id
		));

		if (!accountCoins) {
			result = Storage;
			return false;
		}

		const auto primaryCoins = accountCoins->getNumber<uint32_t>(primaryColumn->second);
		const auto secondaryCoins = accountCoins->getNumber<uint32_t>(secondaryColumn->second);
		if (static_cast<uint64_t>(primaryCoins) + static_cast<uint64_t>(secondaryCoins) < amount) {
			result = RemoveCoins;
			return false;
		}

		primaryCoinsRemoved = std::min(primaryCoins, amount);
		secondaryCoinsRemoved = amount - primaryCoinsRemoved;

		const bool updated = g_database().executeQuery(fmt::format(
			"UPDATE `accounts` SET `{}` = {}, `{}` = {} WHERE `id` = {}",
			primaryColumn->second,
			primaryCoins - primaryCoinsRemoved,
			secondaryColumn->second,
			secondaryCoins - secondaryCoinsRemoved,
			id
		));

		if (!updated) {
			result = Storage;
			return false;
		}

		if (!detail.empty() && primaryCoinsRemoved > 0 && !registerCoinsTransaction(id, CoinTransactionType::Remove, primaryCoinsRemoved, primaryType, detail)) {
			result = Storage;
			return false;
		}

		if (!detail.empty() && secondaryCoinsRemoved > 0 && !registerCoinsTransaction(id, CoinTransactionType::Remove, secondaryCoinsRemoved, secondaryType, detail)) {
			result = Storage;
			return false;
		}

		result = Ok;
		return true;
	});

	if (!success) {
		primaryCoinsRemoved = 0;
		secondaryCoinsRemoved = 0;
		if (result == Ok) {
			return Storage;
		}
	}

	return result;
}

bool AccountRepositoryDB::registerCoinsTransaction(
	const uint32_t &id,
	CoinTransactionType type,
	uint32_t coins,
	CoinType coinType,
	const std::string &description
) {
	bool successful = g_database().executeQuery(
		fmt::format(
			"INSERT INTO `coins_transactions` (`account_id`, `type`, `coin_type`, `amount`, `description`) VALUES ({}, {}, {}, {}, {})",
			id,
			type,
			coinType,
			coins,
			g_database().escapeString(description)
		)
	);

	if (!successful) {
		g_logger().error(
			"Error registering coin transaction! account_id:[{}], type:[{}], coin_type:[{}], coins:[{}], description:[{}]",
			id,
			type,
			coinType,
			coins,
			g_database().escapeString(description)
		);
	}

	return successful;
};

bool AccountRepositoryDB::loadAccountPlayers(std::unique_ptr<AccountInfo> &acc) const {
	auto result = g_database().storeQuery(
		fmt::format("SELECT `name`, `deletion` FROM `players` WHERE `account_id` = {} ORDER BY `name` ASC", acc->id)
	);

	if (!result) {
		g_logger().error("Failed to load account[{}] players!", acc->id);
		return false;
	}

	do {
		if (result->getNumber<uint64_t>("deletion") != 0) {
			continue;
		}

		acc->players.try_emplace({ result->getString("name"), result->getNumber<uint64_t>("deletion") });
	} while (result->next());

	return true;
}

bool AccountRepositoryDB::load(const std::string &query, std::unique_ptr<AccountInfo> &acc) {
	auto result = g_database().storeQuery(query);

	if (result == nullptr) {
		return false;
	}

	acc->id = result->getNumber<uint32_t>("id");
	acc->accountType = result->getNumber<AccountType>("type");
	acc->sessionExpires = result->getNumber<time_t>("expires");
	acc->creationTime = result->getNumber<uint32_t>("creation");
	acc->markStored();
	readPremium(*result, *acc);

	setupLoyaltyInfo(acc);

	return loadAccountPlayers(acc);
}

void AccountRepositoryDB::setupLoyaltyInfo(std::unique_ptr<AccountInfo> &acc) {
	if (acc->premiumDaysPurchased >= acc->premiumRemainingDays && acc->creationTime != 0) {
		return;
	}

	if (acc->premiumDaysPurchased < acc->premiumRemainingDays) {
		acc->premiumDaysPurchased = acc->premiumRemainingDays;
	}

	if (acc->creationTime == 0) {
		acc->creationTime = getTimeNow();
	}

	save(acc);
}
