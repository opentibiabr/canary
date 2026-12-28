/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/conditions/appearance.hpp"
#include "creatures/conditions/attributes.hpp"
#include "creatures/conditions/damage.hpp"
#include "creatures/conditions/speed.hpp"
#include "io/fileloader.hpp"
#include "utils/tools.hpp"

namespace condition_test {
	/**
	 * Builds the expected bytes by hand. Attribute identifiers are written as plain numbers on purpose: they are stored
	 * in the players table, so a test must fail if an enum value changes.
	 */
	class Bytes {
	public:
		Bytes &attribute(uint8_t identifier) {
			m_attributeStarts.push_back(m_data.size());
			return add(identifier);
		}

		template <typename T>
		Bytes &add(T value) {
			const auto raw = std::bit_cast<std::array<char, sizeof(T)>>(value);
			m_data.append(raw.data(), raw.size());
			return *this;
		}

		Bytes &end() {
			return attribute(254);
		}

		const std::string &data() const {
			return m_data;
		}

		const std::vector<size_t> &attributeStarts() const {
			return m_attributeStarts;
		}

	private:
		std::string m_data;
		std::vector<size_t> m_attributeStarts;
	};

	struct Header {
		uint8_t type = 0;
		int32_t id = 0;
		int32_t ticks = 0;
		uint8_t buff = 0;
		uint32_t subId = 0;
		uint16_t tickSound = 0;
		uint16_t addSound = 0;
		uint8_t persistent = 0;
	};

	inline Bytes header(const Header &values) {
		Bytes bytes;
		bytes.attribute(1).add(values.type);
		bytes.attribute(2).add(values.id);
		bytes.attribute(3).add(values.ticks);
		bytes.attribute(27).add(values.buff);
		bytes.attribute(28).add(values.subId);
		bytes.attribute(31).add(values.tickSound);
		bytes.attribute(30).add(values.addSound);
		bytes.attribute(35).add(values.persistent);
		return bytes;
	}

	inline std::string save(const std::shared_ptr<Condition> &condition) {
		PropWriteStream stream;
		condition->serialize(stream);
		size_t size = 0;
		const char* data = stream.getStream(size);
		return { data, size };
	}

	// Same steps as IOLoginDataLoad::loadPlayerConditions. Returns nullptr when the stored data is rejected.
	inline std::shared_ptr<Condition> load(const std::string &data) {
		PropStream stream;
		stream.init(data.data(), data.size());
		const auto condition = Condition::createCondition(stream);
		if (!condition || !condition->unserialize(stream)) {
			return nullptr;
		}
		return condition;
	}

	inline std::string hex(const std::string &data) {
		std::string text;
		for (const char byte : data) {
			text += fmt::format("{:02x}", static_cast<uint8_t>(byte));
		}
		return text;
	}
} // namespace condition_test
