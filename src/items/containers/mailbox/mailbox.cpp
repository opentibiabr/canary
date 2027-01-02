/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "items/containers/mailbox/mailbox.hpp"

#include "creatures/players/player.hpp"
#include "game/game.hpp"
#include "game/scheduling/save_manager.hpp"
#include "items/containers/inbox/inbox.hpp"
#include "map/spectators.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <optional>
	#include <string>
	#include <utility>
#endif

namespace {
	bool canSend(const Item &item) {
		return !item.hasOwner() && (item.getID() == ITEM_PARCEL || item.getID() == ITEM_LETTER);
	}

	/// The first line of the text. Nothing if there is no text, which is not the same as a text with an empty first line.
	std::optional<std::string> readReceiver(const Item &item) {
		const auto text = item.getAttribute<std::string>(ItemAttribute_t::TEXT);
		if (text.empty()) {
			return std::nullopt;
		}
		auto name = getFirstLine(text);
		trimString(name);
		return name;
	}

	/// The name is on the letter, or on the first label of the parcel that has a text. It is empty if there is none.
	std::string findReceiver(const std::shared_ptr<Item> &mail) {
		const auto parcel = mail->getContainer();
		if (!parcel) {
			return readReceiver(*mail).value_or("");
		}

		for (const auto &item : parcel->getItemList()) {
			if (item->getID() != ITEM_LABEL) {
				continue;
			}
			if (auto receiver = readReceiver(*item)) {
				return *std::move(receiver);
			}
		}
		return {};
	}

	void closeForEveryone(const std::shared_ptr<Item> &mail) {
		const auto container = mail->getContainer();
		const auto tile = mail->getTile();
		if (!container || !tile) {
			return;
		}
		for (const auto &spectator : Spectators().find<Player>(tile->getPosition())) {
			spectator->getPlayer()->autoCloseContainers(container);
		}
	}

	/// Changes the mail to its stamped form. That can create another item, so a signed letter receives its text again.
	void stamp(const std::shared_ptr<Item> &mail) {
		const auto writer = mail->getAttribute<std::string>(ItemAttribute_t::WRITER);
		const auto date = mail->getAttribute<time_t>(ItemAttribute_t::DATE);
		const auto text = mail->getAttribute<std::string>(ItemAttribute_t::TEXT);

		const auto stamped = g_game().transformItem(mail, mail->getID() + 1);
		if (stamped && stamped->getID() == ITEM_LETTER_STAMPED && !writer.empty()) {
			stamped->setAttribute(ItemAttribute_t::WRITER, writer);
			stamped->setAttribute(ItemAttribute_t::DATE, date);
			stamped->setAttribute(ItemAttribute_t::TEXT, text);
		}
	}
}

ReturnValue Mailbox::queryAdd(int32_t, const std::shared_ptr<Thing> &thing, uint32_t, uint32_t, const std::shared_ptr<Creature> &) {
	const auto item = thing->getItem();
	return item && canSend(*item) ? RETURNVALUE_NOERROR : RETURNVALUE_NOTPOSSIBLE;
}

void Mailbox::receive(const std::shared_ptr<Thing> &thing) {
	const auto mail = thing->getItem();
	if (!mail || !canSend(*mail)) {
		return;
	}

	const auto receiver = findReceiver(mail);
	if (receiver.empty()) {
		return;
	}
	closeForEveryone(mail);

	const auto player = g_game().getPlayerByName(receiver, true);
	if (!player || g_game().internalMoveItem(mail->getParent(), player->getInbox(), INDEX_WHEREEVER, mail, mail->getItemCount(), nullptr, FLAG_NOLIMIT) != RETURNVALUE_NOERROR) {
		return;
	}

	stamp(mail);
	if (player->isOnline()) {
		player->onReceiveMail();
	} else {
		g_saveManager().savePlayer(player);
	}
}
