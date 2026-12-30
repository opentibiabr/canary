/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include <gtest/gtest.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <cstdint>
	#include <map>
	#include <memory>
	#include <string>

	#include <pugixml.hpp>
#endif

#include "creatures/players/vocations/vocation_data.hpp"
#include "creatures/players/vocations/vocation_reader.hpp"
#include "injection_fixture.hpp"

// Reads vocations from texts and keeps the logs.
class VocationsTest : public ::testing::Test {
protected:
	void SetUp() override {
		m_previousContainer = DI::getTestContainer();
		m_injection = std::make_unique<InjectionFixture>();
		// The logger can be the one of an earlier test, and this empties it.
		(void)m_injection->logger();
	}

	void TearDown() override {
		DI::setTestContainer(m_previousContainer);
		m_injection.reset();
	}

	// The elements are inside the root.
	[[nodiscard]] static std::map<uint16_t, VocationData> read(const std::string &elements) {
		pugi::xml_document document;
		const auto text = "<vocations>" + elements + "</vocations>";
		EXPECT_TRUE(document.load_string(text.c_str())) << text;
		return readVocations(document);
	}

	[[nodiscard]] static bool hasLog(const std::string &level, const std::string &text) {
		return getLogger().hasLogEntry(level, text);
	}

	[[nodiscard]] static size_t countLogs() {
		return getLogger().logCount();
	}

private:
	[[nodiscard]] static const InMemoryLogger &getLogger() {
		return dynamic_cast<const InMemoryLogger &>(g_logger());
	}

	di::extension::injector<>* m_previousContainer = nullptr;
	std::unique_ptr<InjectionFixture> m_injection;
};
