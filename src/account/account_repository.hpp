/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

struct AccountInfo;

enum class AccountErrors_t : uint8_t;
enum class CoinType : uint8_t;
enum class CoinTransactionType : uint8_t;

class AccountRepository {
public:
	AccountRepository() = default;
	virtual ~AccountRepository() = default;

	// Singleton - ensures we don't accidentally copy it
	AccountRepository(const AccountRepository &) = delete;
	void operator=(const AccountRepository &) = delete;

	static AccountRepository &getInstance();

	virtual bool loadByID(const uint32_t &id, std::unique_ptr<AccountInfo> &acc) = 0;
	virtual bool loadByEmailOrName(bool oldProtocol, const std::string &emailOrName, std::unique_ptr<AccountInfo> &acc) = 0;
	virtual bool loadBySession(const std::string &email, std::unique_ptr<AccountInfo> &acc) = 0;
	virtual bool save(const std::unique_ptr<AccountInfo> &accInfo) = 0;
	// Reads the premium time again, before a change that depends on its current value.
	virtual bool refreshPremium(AccountInfo &acc) = 0;

	virtual bool getCharacterByAccountIdAndName(const uint32_t &id, const std::string &name) = 0;

	virtual bool getPassword(const uint32_t &id, std::string &password) = 0;

	virtual bool getCoins(const uint32_t &id, CoinType coinType, uint32_t &coins) = 0;
	// The website changes the coins too, so the balance is changed in the database and never written from an older read.
	virtual bool addCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) = 0;
	virtual AccountErrors_t removeCoins(const uint32_t &id, CoinType coinType, const uint32_t &amount) = 0;
	virtual AccountErrors_t removeCoins(
		const uint32_t &id,
		CoinType primaryType,
		CoinType secondaryType,
		const uint32_t &amount,
		const std::string &detail,
		uint32_t &primaryCoinsRemoved,
		uint32_t &secondaryCoinsRemoved
	) = 0;
	virtual bool registerCoinsTransaction(
		const uint32_t &id,
		CoinTransactionType type,
		uint32_t coins,
		CoinType coinType,
		const std::string &description
	) = 0;
};

constexpr auto g_accountRepository = AccountRepository::getInstance;
