/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#include "creatures/creatures_definitions.hpp"
#include "io/fileloader.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <tuple>
#endif

// The saved values of an effect are declared once, in one function named "saved", which receives an archive. The writer
// writes each declared value in order. The reader has one attribute in hand and gives its value to the declaration that
// has the same identifier, so the attributes can be read in any order.
//
// An archive has:
//   value<Wire>(attribute, member)                     one value, always written
//   property<Wire>(attribute, written, current, set)   one value that may be left out. "set" returns false when it is wrong
//   each<Wire...>(attribute, visit, add)               one attribute for each element. "add" receives its position first
//   pairs<Count>(attribute, get, set)                  one attribute followed by "Count" pairs of index and value
//   record(attribute, fields)                          one attribute followed by a group of fields
//
// Functions given to set or add values must have "auto" parameters: they are only compiled for the
// reader. Use the received value as an argument without a cast, or the writer tries to compile them too.
namespace conditions {
	class FieldWriter {
	public:
		explicit FieldWriter(PropWriteStream &stream) :
			m_stream(stream) { }

		template <typename Wire, typename T>
		void value(ConditionAttr_t attribute, const T &member) {
			start(attribute);
			m_stream.write<Wire>(static_cast<Wire>(member));
		}

		template <typename Wire, typename T, typename Set>
		void property(ConditionAttr_t attribute, bool written, const T &current, Set &&) {
			if (written) {
				value<Wire>(attribute, current);
			}
		}

		template <typename... Wire, typename Visit, typename Add>
		void each(ConditionAttr_t attribute, Visit &&visit, Add &&) {
			visit([this, attribute](Wire... values) {
				start(attribute);
				(m_stream.write<Wire>(values), ...);
			});
		}

		template <size_t Count, typename Get, typename Set>
		void pairs(ConditionAttr_t attribute, Get &&get, Set &&) {
			start(attribute);
			for (size_t index = 0; index < Count; ++index) {
				m_stream.write<uint8_t>(static_cast<uint8_t>(index));
				m_stream.write<int32_t>(get(index));
			}
		}

		template <typename Fields>
		void record(ConditionAttr_t attribute, Fields &&fields) {
			start(attribute);
			fields([this](const auto &field) { m_stream.write(field); });
		}

	private:
		void start(ConditionAttr_t attribute) {
			m_stream.write<uint8_t>(static_cast<uint8_t>(attribute));
		}

		PropWriteStream &m_stream;
	};

	class FieldReader {
	public:
		explicit FieldReader(PropStream &stream) :
			m_stream(stream) { }

		// Offers the next attribute to the declarations that will be visited.
		void offer(uint8_t attribute) {
			m_attribute = attribute;
			m_state = State::Unknown;
		}

		// The attribute in hand was found and its value is right.
		[[nodiscard]] bool accepted() const {
			return m_state == State::Accepted;
		}

		template <typename Wire, typename T>
		void value(ConditionAttr_t attribute, T &member) {
			property<Wire>(attribute, true, member, [&member](Wire read) {
				member = static_cast<T>(read);
				return true;
			});
		}

		template <typename Wire, typename T, typename Set>
		void property(ConditionAttr_t attribute, bool, const T &, Set &&set) {
			Wire read {};
			if (matches(attribute) && take(read) && !set(read)) {
				m_state = State::Wrong;
			}
		}

		template <typename... Wire, typename Visit, typename Add>
		void each(ConditionAttr_t attribute, Visit &&, Add &&add) {
			if (!matches(attribute)) {
				return;
			}
			std::tuple<Wire...> read {};
			const bool complete = std::apply([this](auto &... values) { return (this->take(values) && ...); }, read);
			if (complete) {
				const size_t position = m_positions[m_attribute % m_positions.size()]++;
				std::apply([&](auto... values) { add(position, values...); }, read);
			}
		}

		template <size_t Count, typename Get, typename Set>
		void pairs(ConditionAttr_t attribute, Get &&, Set &&set) {
			if (!matches(attribute)) {
				return;
			}
			for (size_t number = 0; number < Count; ++number) {
				uint8_t index = 0;
				int32_t read = 0;
				if (!take(index) || !take(read)) {
					return;
				}
				set(index, read);
			}
		}

		template <typename Fields>
		void record(ConditionAttr_t attribute, Fields &&fields) {
			if (matches(attribute)) {
				bool complete = true;
				fields([this, &complete](auto &field) { complete = complete && this->take(field); });
			}
		}

	private:
		enum class State : uint8_t {
			Unknown,
			Accepted,
			Wrong,
		};

		[[nodiscard]] bool matches(ConditionAttr_t attribute) const {
			return m_state == State::Unknown && m_attribute == static_cast<uint8_t>(attribute);
		}

		template <typename Wire>
		bool take(Wire &read) {
			m_state = m_stream.read(read) ? State::Accepted : State::Wrong;
			return m_state == State::Accepted;
		}

		PropStream &m_stream;
		// How many elements of each repeated attribute were read. The identifiers are smaller than the size.
		std::array<uint32_t, 64> m_positions {};
		uint8_t m_attribute = 0;
		State m_state = State::Unknown;
	};

	// Reads attributes that must come in the order of the declaration.
	class OrderedReader {
	public:
		explicit OrderedReader(PropStream &stream) :
			m_stream(stream) { }

		template <typename Wire, typename T>
		void value(ConditionAttr_t attribute, T &member) {
			uint8_t found = 0;
			Wire read {};
			m_complete = m_complete && m_stream.read(found) && found == static_cast<uint8_t>(attribute) && m_stream.read(read);
			if (m_complete) {
				member = static_cast<T>(read);
			}
		}

		[[nodiscard]] bool complete() const {
			return m_complete;
		}

	private:
		PropStream &m_stream;
		bool m_complete = true;
	};
} // namespace conditions
