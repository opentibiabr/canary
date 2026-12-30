/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "server/network/protocol/protocol.hpp"
#include "server/network/protocol/protocol_profile.hpp"
#include "server/network/protocol/protocol_session_hint.hpp"
#include "server/network/protocol/spell_data_modification_payload.hpp"
#include "game/movement/position.hpp"
#include "utils/utils_definitions.hpp"
#include "creatures/players/stash_definitions.hpp"
#include "enums/show_message_dialog.hpp"
#include "enums/weapon_proficiency.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <map>
	#include <set>
	#include <utility>
	#include <vector>
	#include <optional>
	#include <string>
#endif

enum class PlayerIcon : uint8_t;
enum class IconBakragore : uint8_t;
enum class ForgeAction_t : uint8_t;
enum MessageClasses : uint8_t;
enum ReturnValue : uint16_t;
enum TextColor_t : uint8_t;
enum OperatingSystem_t : uint8_t;
enum ChannelEvent_t : uint8_t;
enum CyclopediaCharacterInfoType_t : uint8_t;
enum Resource_t : uint8_t;
enum class VipStatus_t : uint8_t;
enum SpellGroup_t : uint8_t;
enum Slots_t : uint8_t;
enum skills_t : int8_t;
enum CombatType_t : uint8_t;
enum SoundMusicEffect_t : uint8_t;
enum SoundAmbientEffect_t : uint16_t;
enum SoundEffect_t : uint16_t;
enum class SourceEffect_t : uint8_t;
enum class HouseAuctionType : uint8_t;
enum class MonkData_t : uint8_t;
enum class ImbuementAction : uint8_t;
enum class HighscoreWorldType_t : uint8_t;
enum class HighscoreBattlEyeType_t : uint8_t;

class NetworkMessage;
class Player;
class VIPGroup;
class Game;
class House;
class Container;
class Tile;
class Connection;
class ProtocolGame;
class LivestreamManager;
class PreySlot;
class TaskHuntingSlot;
class TaskHuntingOption;
class Item;
class Party;
class Creature;
class MonsterType;
class Npc;

struct ModalWindow;
struct Position;
struct Outfit_t;
struct RecentDeathEntry;
struct RecentPvPKillEntry;
struct Achievement;
struct MarketOffer;
struct ShopBlock;
struct MarketOfferEx;
struct HistoryMarketOffer;
struct LightInfo;

using ProtocolGame_ptr = std::shared_ptr<ProtocolGame>;
using ItemVector = std::vector<std::shared_ptr<Item>>;
using InvitedMap = std::map<uint32_t, std::shared_ptr<Player>>;
using UsersMap = std::map<uint32_t, std::shared_ptr<Player>>;
using MarketOfferList = std::list<MarketOffer>;
using HistoryMarketOfferList = std::list<HistoryMarketOffer>;
using StashItemList = std::map<uint16_t, uint32_t>;
using HouseMap = std::map<uint32_t, std::shared_ptr<House>>;

struct TextMessage {
	TextMessage() = default;
	TextMessage(MessageClasses initType, std::string initText) :
		type(initType), text(std::move(initText)) { }

	MessageClasses type = MESSAGE_STATUS;
	std::string text;
	Position position;
	uint16_t channelId {};
	struct
	{
		int32_t value {};
		TextColor_t color = TEXTCOLOR_NONE;
	} primary, secondary;
};

struct PendingWeaponProficiencyReshape {
	uint16_t weaponId = 0;
	uint8_t level = 0;
	uint8_t perkIndex = 0;
	std::vector<ShapedProficiencyPerk> offers;
};

namespace protocol_game_detail {
	enum class RecvbyteModuleRouting : uint8_t {
		Exclusive,
		SharedWithDispatcher,
		DispatcherManaged,
	};

	[[nodiscard]] constexpr RecvbyteModuleRouting getRecvbyteModuleRouting(uint8_t recvbyte) {
		switch (recvbyte) {
			case 0xD2: // Request outfit: clear hireling context, then open the regular outfit window.
				return RecvbyteModuleRouting::SharedWithDispatcher;
			case 0xD3: // Set outfit: the dispatcher parser invokes the hireling module itself.
				return RecvbyteModuleRouting::DispatcherManaged;
			default:
				return RecvbyteModuleRouting::Exclusive;
		}
	}

	// OTClient uses this opcode for the container refresh and for the exiva restrictions, so the size tells them apart.
	[[nodiscard]] constexpr bool isContainerRefresh(bool oldProtocol, bool isOtc, uint16_t otclientV8, size_t unreadBytes) {
		return (oldProtocol || isOtc || otclientV8 > 0) && unreadBytes == 1;
	}

	// OTClient reads six critical hit chance sources; the official client reads seven.
	[[nodiscard]] inline bool usesCriticalChanceEventBonus(const ProtocolProfile* profile, bool isOtc, uint16_t otclientV8) {
		return profile
			&& profile->hasFeature(ProtocolFeature::CurrentPayload)
			&& !isOtc
			&& otclientV8 == 0;
	}

	[[nodiscard]] inline bool routesObjectInformation(const ProtocolProfile* profile) {
		return profile && profile->hasFeature(ProtocolFeature::ObjectInformationPayload);
	}
}

class ProtocolGame final : public Protocol {
public:
	// Static protocol information.
	enum { SERVER_SENDS_FIRST = true };
	// Not required as we send first.
	enum { PROTOCOL_IDENTIFIER = 0 };
	enum { USE_CHECKSUM = true };

	static const char* protocol_name() {
		return "gameworld protocol";
	}

	explicit ProtocolGame(const Connection_ptr &initConnection);

	void login(const std::string &name, uint32_t accnumber, OperatingSystem_t operatingSystem);
	void logout(bool displayEffect, bool forced, SessionEndInformations information = SESSION_END_CONFIRM_QUIT_GAME);

	void AddItem(NetworkMessage &msg, const std::shared_ptr<Item> &item);
	void AddItem(NetworkMessage &msg, uint16_t id, uint8_t count, uint8_t tier) const;

	[[nodiscard]] uint16_t getVersion() const {
		return version;
	}

	[[nodiscard]] const std::string &getClientVersionString() const {
		return clientVersionString;
	}

	// The packets of the Character Bazaar and the Cyclopedia map go only to a client with confirmed layouts.
	[[nodiscard]] bool supportsBazaarAndCyclopediaMap() const;

	[[nodiscard]] const ProtocolProfile* getProtocolProfile() const {
		return protocolProfile;
	}

private:
	ProtocolGame_ptr getThis() {
		return std::static_pointer_cast<ProtocolGame>(shared_from_this());
	}
	void connect(const std::string &playerName, OperatingSystem_t operatingSystem, uint32_t accountId);
	void disconnectClient(const std::string &message) const;
	void writeToOutputBuffer(NetworkMessage &msg);
	[[nodiscard]] bool shouldSuppressPreLoginPacket() const;
	[[nodiscard]] bool isSessionEnding() const;
	void clearReusableSessionHints();

	void release() override;

	void checkCreatureAsKnown(uint32_t id, bool &known, uint32_t &removedKnown);

	bool canSee(int32_t x, int32_t y, int32_t z) const;
	bool canSee(const std::shared_ptr<Creature> &) const;
	bool canSee(const Position &pos) const;

	// we have all the parse methods
	void parsePacket(NetworkMessage &msg) override;
	void parsePacketFromDispatcher(NetworkMessage &msg, uint8_t recvbyte);
	void onRecvFirstMessage(NetworkMessage &msg) override;
	void onConnectionAccepted() override;
	void sendLoginChallenge() override;

	// Parse methods
	void parseAutoWalk(NetworkMessage &msg);
	void parseSetOutfit(NetworkMessage &msg);
	void parseSay(NetworkMessage &msg);
	void parseLookAt(NetworkMessage &msg);
	void parseLookInBattleList(NetworkMessage &msg);

	void parseQuickLoot(NetworkMessage &msg);
	void parseLootContainer(NetworkMessage &msg);
	void parseQuickLootBlackWhitelist(NetworkMessage &msg);

	void sendCreatureHelpers(uint32_t creatureId, uint16_t helpers);

	// Depot search
	void sendDepotItems(const ItemsTierCountList &itemMap, uint16_t count);
	void sendCloseDepotSearch();
	void sendDepotSearchResultDetail(uint16_t itemId, uint8_t tier, uint32_t depotCount, const ItemVector &depotItems, uint32_t inboxCount, const ItemVector &inboxItems, uint32_t stashCount);
	void parseOpenDepotSearch();
	void parseCloseDepotSearch();
	void parseDepotSearchItemRequest(NetworkMessage &msg);
	void parseOpenParentContainer(NetworkMessage &msg);
	void parseRetrieveDepotSearch(NetworkMessage &msg);

	void parseFightModes(NetworkMessage &msg);
	void parseAttack(NetworkMessage &msg);
	void parseFollow(NetworkMessage &msg);

	void sendSessionEndInformation(SessionEndInformations information);

	void sendItemInspection(uint16_t itemId, uint8_t itemCount, const std::shared_ptr<Item> &item, bool cyclopedia);
	void parseInspectionObject(NetworkMessage &msg);

	void parseFriendSystemAction(NetworkMessage &msg);

	void parseCyclopediaCharacterInfo(NetworkMessage &msg);

	void parseHighscores(NetworkMessage &msg);
	void parseImbuementAction(NetworkMessage &msg);
	void parseWeaponProficiency(NetworkMessage &msg);
	void parseTaskHuntingAction(NetworkMessage &msg);
	void parseSetClientOptions(NetworkMessage &msg);
	void parseClientCheck(NetworkMessage &msg);
	void parseSetVocation(NetworkMessage &msg);
	void parseStartOfflineTraining(NetworkMessage &msg);
	void parseContainerAction(NetworkMessage &msg);
	void parseCharacterTradeConfigurationAction(NetworkMessage &msg);
	void parseJoinAggression(NetworkMessage &msg);
	void parseEditGuildMessage(NetworkMessage &msg);
	void parseGetTextForReport(NetworkMessage &msg);
	void parseClientDetails(NetworkMessage &msg);
	void parseBossDifficultySelection(NetworkMessage &msg);
	void parseInspectPlayer(NetworkMessage &msg);
	void parseCyclopediaMapAction(NetworkMessage &msg);
	void parseSetHirelingName(NetworkMessage &msg);
	void sendHighscoresNoData();
	void sendHighscores(const std::vector<HighscoreCharacter> &characters, uint8_t categoryId, uint32_t vocationId, const std::vector<HighscoreWorldType_t> &worldTypes, HighscoreBattlEyeType_t battlEyeType, uint16_t page, uint16_t pages, uint32_t updateTimer);

	void parseGreet(NetworkMessage &msg);
	void parseBugReport(NetworkMessage &msg);
	void parseOfferDescription(NetworkMessage &msg);
	void parsePreyAction(NetworkMessage &msg);
	void parseSendResourceBalance(NetworkMessage &msg);
	void sendAllResourceBalances();
	void parseGetTransactionDetails(NetworkMessage &msg);
	void parseGetObjectInfo(NetworkMessage &msg);
	void parseRuleViolationReport(NetworkMessage &msg);

	void parseBestiarySendRaces();
	void parseBestiarySendCreatures(NetworkMessage &msg);
	void sendBestiaryCharms();
	void sendBestiaryEntryChanged(uint16_t raceid);
	void refreshCyclopediaMonsterTracker(const std::unordered_set<std::shared_ptr<MonsterType>> &trackerSet, bool isBoss);
	void sendTeamFinderList();
	void sendLeaderTeamFinder(bool reset);
	void createLeaderTeamFinder(NetworkMessage &msg);
	void parsePartyAnalyzerAction(NetworkMessage &msg) const;
	void parseLeaderFinderWindow(NetworkMessage &msg);
	void parseMemberFinderWindow(NetworkMessage &msg);
	void parseSendBuyCharmRune(NetworkMessage &msg);
	void parseBestiarysendMonsterData(NetworkMessage &msg);
	void parseCyclopediaMonsterTracker(NetworkMessage &msg);

	void parseTeleport(NetworkMessage &msg);
	void parseThrow(NetworkMessage &msg);
	void parseUseItemEx(NetworkMessage &msg);
	void parseUseWithCreature(NetworkMessage &msg);
	void parseUseItem(NetworkMessage &msg);
	void parseCloseContainer(NetworkMessage &msg);
	void parseUpArrowContainer(NetworkMessage &msg);
	void parseUpdateContainer(NetworkMessage &msg);
	void parseTextWindow(NetworkMessage &msg);
	void parseHouseWindow(NetworkMessage &msg);

	void parseLookInShop(NetworkMessage &msg);
	void parsePlayerBuyOnShop(NetworkMessage &msg);
	void parsePlayerSellOnShop(NetworkMessage &msg);

	void parseQuestLine(NetworkMessage &msg);

	void parseInviteToParty(NetworkMessage &msg);
	void parseJoinParty(NetworkMessage &msg);
	void parseRevokePartyInvite(NetworkMessage &msg);
	void parsePassPartyLeadership(NetworkMessage &msg);
	void parseEnableSharedPartyExperience(NetworkMessage &msg);

	void parseToggleMount(NetworkMessage &msg);

	// Imbuements
	void parseApplyImbuement(NetworkMessage &msg);
	void parseClearImbuement(NetworkMessage &msg);
	void parseCloseImbuementWindow(NetworkMessage &msg);

	void parseModalWindowAnswer(NetworkMessage &msg);
	void parseRewardChestCollect(NetworkMessage &msg);

	void parseBrowseField(NetworkMessage &msg);
	void parseSeekInContainer(NetworkMessage &msg);

	// trade methods
	void parseRequestTrade(NetworkMessage &msg);
	void parseLookInTrade(NetworkMessage &msg);

	// market methods
	void parseMarketLeave();
	void parseMarketBrowse(NetworkMessage &msg);
	void parseMarketCreateOffer(NetworkMessage &msg);
	void parseMarketCancelOffer(NetworkMessage &msg);
	void parseMarketAcceptOffer(NetworkMessage &msg);

	// VIP methods
	void parseAddVip(NetworkMessage &msg);
	void parseRemoveVip(NetworkMessage &msg);
	void parseEditVip(NetworkMessage &msg);
	void parseVipGroupActions(NetworkMessage &msg);

	void parseRotateItem(NetworkMessage &msg);
	void parseConfigureShowOffSocket(NetworkMessage &msg);
	void parseWrapableItem(NetworkMessage &msg);

	// Channel tabs
	void parseChannelInvite(NetworkMessage &msg);
	void parseChannelExclude(NetworkMessage &msg);
	void parseOpenChannel(NetworkMessage &msg);
	void parseOpenPrivateChannel(NetworkMessage &msg);
	void parseCloseChannel(NetworkMessage &msg);

	// Imbuement info
	void addImbuementInfo(NetworkMessage &msg, uint16_t imbuementID, bool isScrollAction = false) const;
	void addTibia1100ImbuementInfo(NetworkMessage &msg, uint16_t imbuementID) const;
	void addAvailableImbuementsInfo(NetworkMessage &msg, const std::shared_ptr<Item> &item, phmap::flat_hash_map<uint16_t, uint16_t> &neededItems, bool isScrollAction = false) const;

	// Send functions
	void sendChannelMessage(const std::string &author, const std::string &text, SpeakClasses type, uint16_t channel);
	void sendChannelEvent(uint16_t channelId, const std::string &playerName, ChannelEvent_t channelEvent);
	void sendClosePrivate(uint16_t channelId);
	void sendCreatePrivateChannel(uint16_t channelId, const std::string &channelName);
	void sendChannelsDialog();
	void sendChannel(uint16_t channelId, const std::string &channelName, const UsersMap* channelUsers, const InvitedMap* invitedUsers);
	void sendOpenPrivateChannel(const std::string &receiver);
	void sendExperienceTracker(int64_t rawExp, int64_t finalExp);
	void sendToChannel(const std::shared_ptr<Creature> &creature, SpeakClasses type, const std::string &text, uint16_t channelId);
	void sendPrivateMessage(const std::shared_ptr<Player> &speaker, SpeakClasses type, const std::string &text);
	void sendIcons(const std::unordered_set<PlayerIcon> &iconSet, const IconBakragore iconBakragore);
	void sendIconBakragore(const IconBakragore icon);
	void sendFYIBox(const std::string &message);

	void openImbuementWindow(ImbuementAction action, const std::shared_ptr<Item> &item = nullptr);
	void openTibia1100ImbuementWindow(const std::shared_ptr<Item> &item);
	void sendImbuementResult(const std::string &message, ShowMessageDialogType messageType = ShowMessageDialogType::ImbuementError);
	void closeImbuementWindow();

	void sendItemsPrice();

	// Forge System
	void sendForgingData();
	void sendOpenForge();
	void sendForgeError(ReturnValue returnValue);
	void closeForgeWindow();
	void parseForgeEnter(NetworkMessage &msg);
	void parseForgeBrowseHistory(NetworkMessage &msg);

	void sendForgeResult(ForgeAction_t actionType, uint16_t leftItemId, uint8_t leftTier, uint16_t rightItemId, uint8_t rightTier, bool success, uint8_t bonus, uint8_t coreCount, bool convergence);
	void sendForgeHistory(uint16_t page, uint8_t entriesPerPage);
	void sendForgeSkillStats(NetworkMessage &msg) const;
	double getForgeSkillStat(Slots_t slot, bool applyAmplification = true) const;

	void sendBosstiaryData();
	void parseSendBosstiary();
	void parseSendBosstiarySlots();
	void parseBosstiarySlot(NetworkMessage &msg);
	void sendPodiumDetails(NetworkMessage &msg, const std::vector<uint16_t> &toSendMonsters, bool isBoss) const;
	void sendMonsterPodiumWindow(const std::shared_ptr<Item> &podium, const Position &position, uint16_t itemId, uint8_t stackPos);
	void parseSetMonsterPodium(NetworkMessage &msg) const;
	void sendBosstiaryCooldownTimer();
	void sendBosstiaryEntryChanged(uint32_t bossid);

	void sendAllowBugReport();
	void sendDistanceShoot(const Position &from, const Position &to, uint16_t type, SourceEffect_t source);
	void sendDistanceShoot(const Position &from, const Position &to, uint16_t type);
	void sendMagicEffect(const Position &pos, uint16_t type, SourceEffect_t source);
	void sendMagicEffect(const Position &pos, uint16_t type);
	void removeMagicEffect(const Position &pos, uint16_t type);
	void sendRestingStatus(uint8_t protection);
	void sendCreatureHealth(const std::shared_ptr<Creature> &creature);
	void sendPartyCreatureUpdate(const std::shared_ptr<Creature> &target);
	void sendPartyCreatureShield(const std::shared_ptr<Creature> &target);
	void sendPartyCreatureSkull(const std::shared_ptr<Creature> &target);
	void sendPartyCreatureHealth(const std::shared_ptr<Creature> &target, uint8_t healthPercent);
	void sendPartyPlayerMana(const std::shared_ptr<Player> &target, uint8_t manaPercent);
	void sendPartyCreatureShowStatus(const std::shared_ptr<Creature> &target, bool showStatus);
	void sendPartyPlayerVocation(const std::shared_ptr<Player> &target);
	void sendPlayerVocation(const std::shared_ptr<Player> &target);
	void sendSkills();
	void addSpecializedMagicSkillBoosts(NetworkMessage &msg) const;
	void sendPing();
	void sendPingBack();
	void sendCreatureTurn(const std::shared_ptr<Creature> &creature, uint32_t stackpos);
	void sendCreatureSay(const std::shared_ptr<Creature> &creature, SpeakClasses type, const std::string &text, const Position* pos = nullptr);

	// Unjust Panel
	void sendUnjustifiedPoints(const uint8_t &dayProgress, const uint8_t &dayLeft, const uint8_t &weekProgress, const uint8_t &weekLeft, const uint8_t &monthProgress, const uint8_t &monthLeft, const uint8_t &skullDuration);
	void sendOpenPvpSituations(uint8_t openPvpSituations);

	void sendCancelWalk();
	void sendChangeSpeed(const std::shared_ptr<Creature> &creature, uint16_t speed);
	void sendCancelTarget();
	void sendCreatureOutfit(const std::shared_ptr<Creature> &creature, const Outfit_t &outfit);
	void sendStats();
	void sendBasicData();
	void sendSpellDataModifications();
	void sendTextMessage(const TextMessage &message);
	bool sendCipsoft860SpecialTextMessage(const TextMessage &message, MessageClasses internalType);
	void sendReLoginWindow(uint8_t unfairFightReduction);

	void sendTutorial(uint8_t tutorialId);
	void sendAddMarker(const Position &pos, uint8_t markType, const std::string &desc);

	void sendCyclopediaRaidMarker(const Position &position, bool active);

	void sendCyclopediaMapDiscoveryData(uint16_t currentAreaId = 0);
	void sendCyclopediaDiscovery();
	void sendCyclopediaMapCurrentArea(uint16_t areaId);
	void sendCyclopediaMapDonations();
	void sendCyclopediaMapSetDiscoveryArea(uint16_t areaId);
	void sendCyclopediaCharacterNoData(CyclopediaCharacterInfoType_t characterInfoType, uint8_t errorCode);
	void sendCyclopediaCharacterBaseInformation();
	void sendCyclopediaCharacterGeneralStats();
	void sendCyclopediaCharacterRecentDeaths(uint16_t page, uint16_t pages, const std::vector<RecentDeathEntry> &entries);
	void sendCyclopediaCharacterRecentPvPKills(uint16_t page, uint16_t pages, const std::vector<RecentPvPKillEntry> &entries);
	void sendCyclopediaCharacterAchievements(uint16_t secretsUnlocked, const std::vector<std::pair<Achievement, uint32_t>> &achievementsUnlocked);
	void sendCyclopediaCharacterItemSummary(const ItemsTierCountList &inventoryItems, const ItemsTierCountList &storeInboxItems, const StashItemList &stashItems, const ItemsTierCountList &depotBoxItems, const ItemsTierCountList &inboxItems);
	void sendCyclopediaCharacterOutfitsMounts();
	void sendCyclopediaCharacterStoreSummary();
	void sendCyclopediaCharacterInspection();
	void sendCyclopediaCharacterBadges();
	void sendCyclopediaCharacterTitles();
	void sendCyclopediaCharacterOffenceStats();
	void sendCyclopediaCharacterDefenceStats();
	void sendCyclopediaCharacterMiscStats();

	void sendHousesInfo();
	void parseCyclopediaHouseAuction(NetworkMessage &msg);
	void sendCyclopediaHouseList(HouseMap houses);
	void sendHouseAuctionMessage(uint32_t houseId, HouseAuctionType type, uint8_t index, bool bidSuccess);

	void sendCreatureWalkthrough(const std::shared_ptr<Creature> &creature, bool walkthrough);
	void sendCreatureShield(const std::shared_ptr<Creature> &creature);
	void sendCreatureEmblem(const std::shared_ptr<Creature> &creature);
	void sendCreatureSkull(const std::shared_ptr<Creature> &creature);
	void sendCreatureType(const std::shared_ptr<Creature> &creature, uint8_t creatureType);

	void sendShop(const std::shared_ptr<Npc> &npc);
	void sendCloseShop();
	void sendClientCheck();
	void sendGameNews();
	void sendResourcesBalance(uint64_t money = 0, uint64_t bank = 0, uint64_t preyCards = 0, uint64_t taskHunting = 0, uint64_t forgeDust = 0, uint64_t forgeSliver = 0, uint64_t forgeCores = 0);
	void sendLunarAscensionOrbBalance();
	void sendResourceBalance(Resource_t resourceType, uint64_t value);
	void sendCharmResourcesBalance(uint32_t charm = 0, uint32_t minorCharm = 0, uint32_t maxCharm = 0, uint32_t maxMinorCharm = 0);
	void sendCharmResourceBalance(CharmResource_t resourceType, uint32_t value);
	void sendSaleItemList(const std::vector<ShopBlock> &shopVector, const std::map<uint16_t, uint16_t> &inventoryMap);
	void sendMarketEnter();
	void updateCoinBalance();
	void sendMarketLeave();
	void sendMarketBrowseItem(uint16_t itemId, const MarketOfferList &buyOffers, const MarketOfferList &sellOffers, uint8_t tier);
	void sendMarketAcceptOffer(const MarketOfferEx &offer);
	void sendMarketBrowseOwnOffers(const MarketOfferList &buyOffers, const MarketOfferList &sellOffers);
	void sendMarketCancelOffer(const MarketOfferEx &offer);
	void sendMarketBrowseOwnHistory(const HistoryMarketOfferList &buyOffers, const HistoryMarketOfferList &sellOffers);
	void sendMarketDetail(uint16_t itemId, uint8_t tier);
	void sendTradeItemRequest(const std::string &traderName, const std::shared_ptr<Item> &item, bool ack);
	void sendCloseTrade();
	void updatePartyTrackerAnalyzer(const std::shared_ptr<Party> &party, bool force = false);

	void sendTextWindow(uint32_t windowTextId, uint32_t itemId, const std::string &text);
	void sendTextWindow(uint32_t windowTextId, const std::shared_ptr<Item> &item, uint16_t maxlen, bool canWrite);
	void sendHouseWindow(uint32_t windowTextId, const std::string &text);
	void sendOutfitWindow();
	void sendPodiumWindow(const std::shared_ptr<Item> &podium, const Position &position, uint16_t itemId, uint8_t stackpos);

	void sendUpdatedVIPStatus(uint32_t guid, VipStatus_t newStatus);
	void sendVIP(uint32_t guid, const std::string &name, const std::string &description, uint32_t icon, bool notify, VipStatus_t status);
	void sendVIPGroups();

	void sendPendingStateEntered();
	void sendEnterWorld();

	void sendFightModes();

	void sendCreatureLight(const std::shared_ptr<Creature> &creature);
	void sendCreatureIcon(const std::shared_ptr<Creature> &creature);
	void sendUpdateCreature(const std::shared_ptr<Creature> &creature);
	void sendWorldLight(const LightInfo &lightInfo);
	void sendTibiaTime(int32_t time);

	void sendCreatureSquare(const std::shared_ptr<Creature> &creature, SquareColor_t color);
	void sendCreatureMark(const std::shared_ptr<Creature> &creature, CreatureMark_t mark);

	void sendSpellCooldown(uint16_t spellId, uint32_t time);
	void sendSpellGroupCooldown(SpellGroup_t groupId, uint32_t time);
	void sendUseItemCooldown(uint32_t time);

	void sendCoinBalance();

	void sendPreyTimeLeft(const std::unique_ptr<PreySlot> &slot);
	void sendPreyData(const std::unique_ptr<PreySlot> &slot);
	void sendPreyPrices();

	// tiles
	void sendMapDescription(const Position &pos);

	void sendAddTileItem(const Position &pos, uint32_t stackpos, const std::shared_ptr<Item> &item);
	void sendUpdateTileItem(const Position &pos, uint32_t stackpos, const std::shared_ptr<Item> &item);
	void sendRemoveTileThing(const Position &pos, uint32_t stackpos, std::source_location loc = std::source_location::current());
	void sendUpdateTileCreature(const Position &pos, uint32_t stackpos, const std::shared_ptr<Creature> &creature);
	void sendUpdateTile(const std::shared_ptr<Tile> &tile, const Position &pos);

	void sendAddCreature(const std::shared_ptr<Creature> &creature, const Position &pos, int32_t stackpos, bool isLogin);
	void sendMoveCreature(const std::shared_ptr<Creature> &creature, const Position &newPos, int32_t newStackPos, const Position &oldPos, int32_t oldStackPos, bool teleport);

	// containers
	void sendAddContainerItem(uint8_t cid, uint16_t slot, const std::shared_ptr<Item> &item);
	void sendUpdateContainerItem(uint8_t cid, uint16_t slot, const std::shared_ptr<Item> &item);
	void sendRemoveContainerItem(uint8_t cid, uint16_t slot, const std::shared_ptr<Item> &lastItem);

	void sendContainer(uint8_t cid, const std::shared_ptr<Container> &container, bool hasParent, uint16_t firstIndex);
	void sendCloseContainer(uint8_t cid);

	// quickloot
	void sendLootContainers();
	void sendLootStats(const std::shared_ptr<Item> &item, uint8_t count);

	// inventory
	void sendInventoryItem(Slots_t slot, const std::shared_ptr<Item> &item);
	void sendInventoryIds();

	// messages
	void sendModalWindow(const ModalWindow &modalWindow);

	// analyzers
	void sendKillTrackerUpdate(const std::shared_ptr<Container> &corpse, const std::string &name, Outfit_t creatureOutfit);
	void sendUpdateSupplyTracker(const std::shared_ptr<Item> &item);
	void sendUpdateImpactTracker(CombatType_t primaryType, int32_t primaryAmount, CombatType_t secondaryType, int32_t secondaryAmount);
	void sendImpactTrackerPart(CombatType_t type, int32_t amount);
	void sendUpdateInputAnalyzer(CombatType_t type, int32_t amount, const std::string &target);

	// Hotkey equip/dequip item
	void parseHotkeyEquip(NetworkMessage &msg);

	// Help functions
	// translate a tile to clientreadable format
	void GetTileDescription(const std::shared_ptr<Tile> &tile, NetworkMessage &msg);
	void GetCipsoft860TileDescription(const std::shared_ptr<Tile> &tile, NetworkMessage &msg);

	// translate a floor to clientreadable format
	void GetFloorDescription(NetworkMessage &msg, int32_t x, int32_t y, int32_t z, int32_t width, int32_t height, int32_t offset, int32_t &skip);

	// translate a map area to clientreadable format
	void GetMapDescription(int32_t x, int32_t y, int32_t z, int32_t width, int32_t height, NetworkMessage &msg);

	void AddCreature(NetworkMessage &msg, const std::shared_ptr<Creature> &creature, bool known, uint32_t remove);
	void AddPlayerStats(NetworkMessage &msg);
	void AddOutfit(NetworkMessage &msg, const Outfit_t &outfit, bool addMount = true);
	void AddPlayerSkills(NetworkMessage &msg);
	// Blessing
	void sendBlessingWindow();
	void sendBlessStatus();
	// End Blessing
	void sendPremiumTrigger();
	void sendMessageDialog(const std::string &message, ShowMessageDialogType messageType);
	void AddWorldLight(NetworkMessage &msg, LightInfo lightInfo);
	void AddCreatureLight(NetworkMessage &msg, const std::shared_ptr<Creature> &creature);

	// tiles
	static void RemoveTileThing(NetworkMessage &msg, const Position &pos, uint32_t stackpos);

	void sendTaskHuntingData(const std::unique_ptr<TaskHuntingSlot> &slot);

	void MoveUpCreature(NetworkMessage &msg, const std::shared_ptr<Creature> &creature, const Position &newPos, const Position &oldPos);
	void MoveDownCreature(NetworkMessage &msg, const std::shared_ptr<Creature> &creature, const Position &newPos, const Position &oldPos);

	// shop
	void AddHiddenShopItem(NetworkMessage &msg);
	void AddShopItem(NetworkMessage &msg, const ShopBlock &shopBlock);

	// otclient
	void parseExtendedOpcode(NetworkMessage &msg);

	// OTCv8
	void sendFeatures();
	// OTCR
	void sendOTCRFeatures();
	void sendAttachedEffect(const std::shared_ptr<Creature> &creature, uint16_t effectId);
	void sendDetachEffect(const std::shared_ptr<Creature> &creature, uint16_t effectId);
	void sendShader(const std::shared_ptr<Creature> &creature, const std::string &shaderName);
	void sendMapShader(const std::string &shaderName);
	void sendPlayerTyping(const std::shared_ptr<Creature> &creature, uint8_t typing);
	void parsePlayerTyping(NetworkMessage &msg);
	void AddOutfitCustomOTCR(NetworkMessage &msg, const Outfit_t &outfit);
	void sendOutfitWindowCustomOTCR(NetworkMessage &msg);

	void parseInventoryImbuements(NetworkMessage &msg);
	void sendInventoryImbuements(const std::map<Slots_t, std::shared_ptr<Item>> &items);

	// reloadCreature
	void reloadCreature(const std::shared_ptr<Creature> &creature);

	void getForgeInfoMap(const std::shared_ptr<Item> &item, std::map<uint16_t, std::map<uint8_t, uint16_t>> &itemsMap) const;

	// Wheel
	void parseOpenWheel(NetworkMessage &msg);
	void sendOpenWheelWindow(uint32_t ownerId);
	void sendGemAtelierGemRevealed(uint16_t gemIndex);
	void parseSaveWheel(NetworkMessage &msg);
	void parseWheelGemAction(NetworkMessage &msg);

	void sendWeaponProficiency(uint16_t weaponId);
	void sendWeaponProficiencyWindow(uint16_t weaponId);
	void sendWeaponProficiencyReshapeOffers(uint16_t weaponId, uint8_t proficiencyLevel, uint8_t perkIndex, const std::vector<ShapedProficiencyPerk> &offers);

	void sendClientLoginPreamble(OperatingSystem_t operatingSystem);
	void castViewerLogin(const std::string &name, const std::string &password, OperatingSystem_t operatingSystem);
	void sendLivestreamViewerAppear(const std::shared_ptr<Player> &foundPlayer);
	void syncLivestreamViewerOpenContainers(const std::shared_ptr<Player> &foundPlayer);
	void resendLivestreamViewerContainer(NetworkMessage &msg);
	bool canWatchLivestream(const std::shared_ptr<Player> &foundPlayer, const std::string &password);

	/**
	 * @brief Sends monk-specific data to the client.
	 *
	 * This function is used to communicate changes related to monk gameplay elements, like Harmony, Serenity, or legacy Virtue states.
	 *
	 * @param type The type of monk data to send (e.g., Harmony, Serenity).
	 * @param value The value associated with the monk data type (e.g., on/off or specific level).
	 */
	void sendMonkData(MonkData_t type, uint8_t value);

	/**
	 * @brief Sends the complete list of vocation-specific active spell IDs.
	 */
	void sendVocationSpecificActiveSpells(const std::vector<uint16_t> &spellIds);

	/**
	 * @brief Parses and updates the "Aim At Target" spell state sent by the client.
	 *
	 * This function processes a list of spells and whether the player wants them to aim at their current target.
	 *
	 * @param msg The network message containing the spell list and aim states.
	 */
	void parseAimAtTarget(NetworkMessage &msg);

	friend class Player;
	friend class PlayerRemovalTest;
	friend class SkillAdvanceGameEventTest;
	friend class PlayerWheel;
	friend class PlayerVIP;
	friend class PlayerAttachedEffects;
	friend class LivestreamManager;
	friend class PingTimeoutTest;

	std::unordered_set<uint32_t> knownCreatureSet;
	// Known creatures with an old emblem in the client. They are sent complete, as unknown ones, the next time they appear.
	std::unordered_set<uint32_t> m_outdatedEmblems;
	std::shared_ptr<Player> player = nullptr;

	uint32_t eventConnect = 0;
	uint32_t challengeTimestamp = 0;
	uint16_t version = 0;
	int32_t clientVersion = 0;
	std::string clientVersionString;
	const ProtocolProfile* protocolProfile = &ProtocolProfileRegistry::getCurrentProfile();
	InitialConnectionBehavior initialConnectionBehavior = ProtocolProfileRegistry::defaultModernInitialBehavior();
	std::optional<ProtocolSessionHintLease> sessionHintLease;
	std::optional<PendingWeaponProficiencyReshape> pendingWeaponProficiencyReshape;
	SpellDataModificationCache m_lastSpellDataModifications;

	uint8_t challengeRandom = 0;

	bool debugAssertSent = false;
	bool acceptPackets = false;

	uint64_t cyclopediaDonationNextRequest = 0;
	bool characterAuctionProbeSent = false;
	uint64_t characterAuctionProbeNextSend = 0;
	uint64_t characterAuctionCatalogExpires = 0;
	uint32_t characterAuctionMinimumEnd = 0;
	uint32_t characterAuctionMaximumEnd = 0;
	std::set<ItemsTierKey> characterAuctionCatalogItems;
	std::set<uint16_t> characterAuctionCatalogArguments;
	std::map<uint16_t, std::string> characterAuctionArgumentLabels;
	std::vector<uint8_t> characterAuctionValidatedRequest;
	void sendCharacterAuctionProbe();
	std::vector<std::pair<std::string, bool>> getCharacterAuctionEligibility() const;

	bool loggedIn = false;
	bool suppressPreLoginPackets = false;

	bool oldProtocol = false;
	bool isOTC = false;
	bool isOTCR = false;

	uint16_t otclientV8 = 0;
	bool m_isLivestreamBroadcaster = false;
	bool m_isLivestreamViewer = false;
	int64_t m_livestreamMessageCooldownTime = 0;
	uint32_t m_livestreamMessageCount = 0;

	// ProtocolGame instances are per-connection and handled on the connection thread,
	// so the fine-grained throttle here does not require cross-thread synchronization.
	uint64_t m_nextPartyAnalyzerUpdate = 0;

	void sendOpenStash();
	void parseStashWithdraw(NetworkMessage &msg);
	void sendSpecialContainersAvailable();
	void addBless();
	void parsePacketDead(uint8_t recvbyte);
	void addCreatureIcon(NetworkMessage &msg, const std::shared_ptr<Creature> &creature);

	void sendSingleSoundEffect(const Position &pos, SoundEffect_t id, SourceEffect_t source);
	void sendDoubleSoundEffect(const Position &pos, SoundEffect_t mainSoundId, SourceEffect_t mainSource, SoundEffect_t secondarySoundId, SourceEffect_t secondarySource);
	void sendAmbientSoundEffect(const SoundAmbientEffect_t id);
	void sendMusicSoundEffect(const SoundMusicEffect_t id);

	void sendSkillAdvance(skills_t skill, uint16_t skillLevel);
	void sendTakeScreenshot(Screenshot_t screenshotType, uint8_t skillId = 0, uint16_t skillLevel = 0, const std::string &achievementName = "", uint16_t raceId = 0, uint8_t bestiaryStep = 0);
	void sendClientEventSpellUnlocked(uint32_t spellId);
	void sendDisableLoginMusic();

	uint8_t m_playerDeathTime = 0;

	void resetPlayerDeathTime() {
		m_playerDeathTime = 0;
	}

	void parseExivaRestrictions(NetworkMessage &msg);
	void sendExivaRestrictions(
		bool isLogin = false,
		const std::vector<std::string> &addedPlayerNames = {},
		const std::vector<std::string> &removedPlayerNames = {},
		const std::vector<std::string> &addedGuildNames = {},
		const std::vector<std::string> &removedGuildNames = {}
	);
};
