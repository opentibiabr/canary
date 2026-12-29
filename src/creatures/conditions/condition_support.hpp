/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#pragma once

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <cmath>
	#include <array>
	#include <cstddef>
	#include <cstdint>
	#include <iterator>
	#include <limits>
	#include <memory>
	#include <utility>
	#include <vector>
#endif

namespace conditions {
	// Keeps a number inside the range of T.
	template <typename T>
	[[nodiscard]] constexpr T saturate(int64_t value) {
		return static_cast<T>(std::clamp<int64_t>(value, std::numeric_limits<T>::min(), std::numeric_limits<T>::max()));
	}

	// Drops the decimals. Numbers that do not fit go to the nearest limit, and "not a number" is 0.
	[[nodiscard]] inline int32_t truncateToInt(double value) {
		if (std::isnan(value)) {
			return 0;
		}
		return static_cast<int32_t>(std::clamp(value, static_cast<double>(std::numeric_limits<int32_t>::min()), static_cast<double>(std::numeric_limits<int32_t>::max())));
	}

	// Divides and rounds to the nearest, with halves away from zero. The divisor is positive.
	[[nodiscard]] constexpr int64_t divideRounded(int64_t value, int64_t divisor) {
		const int64_t half = divisor / 2;
		return value < 0 ? (value - half) / divisor : (value + half) / divisor;
	}

	// The size of a number, without its sign.
	[[nodiscard]] constexpr int32_t magnitude(int64_t value) {
		return saturate<int32_t>(value < 0 ? -value : value);
	}

	// A list that keeps up to Inline values inside itself, so copying a short list does not allocate memory.
	template <typename T, size_t Inline>
	class ShortList {
	public:
		[[nodiscard]] size_t size() const {
			return m_many.empty() ? m_fewSize : m_many.size();
		}
		[[nodiscard]] T* begin() {
			return m_many.empty() ? m_few.data() : m_many.data();
		}
		[[nodiscard]] const T* begin() const {
			return m_many.empty() ? m_few.data() : m_many.data();
		}
		[[nodiscard]] T* end() {
			return begin() + size();
		}
		[[nodiscard]] const T* end() const {
			return begin() + size();
		}
		[[nodiscard]] T &operator[](size_t position) {
			return begin()[position];
		}

		// Puts the value before the position. The position comes from this list.
		T &insert(const T* before, T value) {
			const auto position = before - begin();
			if (m_many.empty() && m_fewSize < Inline) {
				const auto place = m_few.begin() + position;
				std::move_backward(place, m_few.begin() + m_fewSize, m_few.begin() + m_fewSize + 1);
				*place = std::move(value);
				++m_fewSize;
				return *place;
			}
			if (m_many.empty()) {
				m_many.reserve(Inline * 2);
				std::move(m_few.begin(), m_few.end(), std::back_inserter(m_many));
				m_fewSize = 0;
			}
			return *m_many.insert(m_many.begin() + position, std::move(value));
		}

	private:
		std::array<T, Inline> m_few {};
		size_t m_fewSize = 0;
		// Used in place of the other one when the values do not fit there.
		std::vector<T> m_many;
	};

	// Something that belongs to one running condition, such as the amount given to its creature. A copy starts empty, so
	// a copied condition never undoes what the original did. Moving keeps the value.
	template <typename T>
	struct Unshared {
		T value {};

		Unshared() = default;
		Unshared(const Unshared &) noexcept { }
		Unshared(Unshared &&other) noexcept :
			value(std::exchange(other.value, T {})) { }
		Unshared &operator=(const Unshared &other) noexcept {
			if (this != &other) {
				value = T {};
			}
			return *this;
		}
		Unshared &operator=(Unshared &&other) noexcept {
			if (this != &other) {
				value = std::exchange(other.value, T {});
			}
			return *this;
		}
		~Unshared() = default;

		// Gives the value and leaves it empty.
		T take() {
			return std::exchange(value, T {});
		}
	};
} // namespace conditions
