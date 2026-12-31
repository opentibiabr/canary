/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "account/account_repository.hpp"

enum class CoinType : uint8_t;
enum class CoinTransactionType : uint8_t;

class AccountRepositoryDB final : public AccountRepository {
public:
	AccountRepositoryDB();

	bool loadByID(const uint32_t &id, std::unique_ptr<AccountInfo> &acc) override;
	bool loadByEmailOrName(bool oldProtocol, const std::string &emailOrName, std::unique_ptr<AccountInfo> &acc) override;
	bool loadBySession(const std::string &sessionKey, std::unique_ptr<AccountInfo> &acc) override;
	bool save(const std::unique_ptr<AccountInfo> &accInfo) override;
	bool refreshPremium(AccountInfo &acc) override;

	bool getCharacterByAccountIdAndName(const uint32_t &id, const std::string &name) override;

	bool getPassword(const uint32_t &id, std::string &password) override;

	bool getCoins(const uint32_t &id, CoinType coinType, uint32_t &coins) override;
	bool addCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) override;
	AccountErrors_t removeCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) override;
	AccountErrors_t removeCoins(
		const uint32_t &id,
		CoinType primaryType,
		CoinType secondaryType,
		const uint32_t &amount,
		const std::string &detail,
		uint32_t &primaryCoinsRemoved,
		uint32_t &secondaryCoinsRemoved
	) override;
	bool registerCoinsTransaction(
		const uint32_t &id,
		CoinTransactionType type,
		uint32_t coins,
		CoinType coinType,
		const std::string &description
	) override;

private:
	std::unordered_map<CoinType, std::string> coinTypeToColumn {};

	// `newBalance` receives the coins of the account and returns the new ones. Less than zero means that it cannot pay.
	AccountErrors_t changeCoins(uint32_t id, CoinType coinType, const std::function<int64_t(int64_t)> &newBalance);
	bool load(const std::string &query, std::unique_ptr<AccountInfo> &acc);
	bool loadAccountPlayers(std::unique_ptr<AccountInfo> &acc) const;
	void setupLoyaltyInfo(std::unique_ptr<AccountInfo> &acc);
};
