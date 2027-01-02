/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "creatures/players/management/online_names.hpp"

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <memory>
	#include <string>
	#include <string_view>
#endif

#include "creatures/players/player.hpp"
#include "injection_fixture.hpp"
#include "items/item.hpp"

class OnlineNamesTest : public ::testing::Test {
protected:
	void SetUp() override {
		auto &items = Item::items.getItems();
		m_originalItemCount = items.size();
		if (items.empty()) {
			// The player creates an inbox, which needs an item type.
			items.emplace_back();
		}
	}

	void TearDown() override {
		Item::items.getItems().resize(m_originalItemCount);
	}

	static std::shared_ptr<Player> createPlayer(const std::string &name) {
		auto player = std::make_shared<Player>();
		player->setName(name);
		return player;
	}

	std::shared_ptr<Player> enter(const std::string &name) {
		auto player = createPlayer(name);
		m_names.add(player);
		return player;
	}

	void leave(const std::shared_ptr<Player> &player) {
		m_names.remove(player);
	}

	std::shared_ptr<Player> find(const std::string &name) const {
		return m_names.find(name);
	}

	void expectFound(std::string_view start, const std::shared_ptr<Player> &expected) const {
		std::shared_ptr<Player> player;
		EXPECT_EQ(RETURNVALUE_NOERROR, m_names.findByStart(start, player)) << start;
		EXPECT_EQ(expected, player) << start;
	}

	void expectError(std::string_view start, ReturnValue error) const {
		// An error does not change the player that the caller has.
		const auto previous = createPlayer("Previous");
		auto player = previous;
		EXPECT_EQ(error, m_names.findByStart(start, player)) << start;
		EXPECT_EQ(previous, player) << start;
	}

private:
	InjectionFixture m_injection;
	OnlineNames m_names;
	std::size_t m_originalItemCount = 0;
};

TEST_F(OnlineNamesTest, FindsAPlayerByTheFullName) {
	const auto eduardo = enter("Eduardo");

	EXPECT_EQ(eduardo, find("eduardo"));
	EXPECT_EQ(nullptr, find("edu"));
	EXPECT_EQ(nullptr, find(""));

	leave(eduardo);
	EXPECT_EQ(nullptr, find("eduardo"));
}

TEST_F(OnlineNamesTest, FindsTheOnlyNameWithTheStart) {
	const auto eduardo = enter("Eduardo");
	const auto eric = enter("Eric the Knight");

	expectFound("ed", eduardo);
	expectFound("eric t", eric);
	expectFound("eduardo", eduardo);
}

TEST_F(OnlineNamesTest, RefusesAStartOfMoreThanOneName) {
	const auto eduardo = enter("Eduardo");
	const auto eric = enter("Eric");

	expectError("e", RETURNVALUE_NAMEISTOOAMBIGUOUS);
	expectError("", RETURNVALUE_NAMEISTOOAMBIGUOUS);
}

TEST_F(OnlineNamesTest, RefusesAFullNameThatIsTheStartOfAnother) {
	const auto bob = enter("Bob");
	const auto bobby = enter("Bobby");

	expectError("bob", RETURNVALUE_NAMEISTOOAMBIGUOUS);
	expectFound("bobb", bobby);
	EXPECT_EQ(bob, find("bob"));
}

TEST_F(OnlineNamesTest, DoesNotFindANameThatIsNotOnline) {
	expectError("", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);

	const auto eduardo = enter("Eduardo");

	expectError("f", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
	expectError("a", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
	expectError("eduardo the great", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, ForgetsOnlyThePlayerThatLeaves) {
	const auto bob = enter("Bob");
	const auto bobby = enter("Bobby");

	leave(bob);
	leave(createPlayer("Bo"));
	expectFound("b", bobby);

	leave(bobby);
	expectError("b", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, KeepsTheLastPlayerWithTheSameName) {
	const auto first = enter("Bob");
	const auto second = enter("Bob");

	expectFound("b", second);
	EXPECT_EQ(second, find("bob"));

	leave(second);
	expectError("b", RETURNVALUE_PLAYERWITHTHISNAMEISNOTONLINE);
}

TEST_F(OnlineNamesTest, FindsNamesWithCharactersOutsideAscii) {
	const auto joerg = enter("J\xF6rg");
	const auto jorge = enter("Jorge");

	expectFound("j\xF6", joerg);
	expectError("j", RETURNVALUE_NAMEISTOOAMBIGUOUS);
}
