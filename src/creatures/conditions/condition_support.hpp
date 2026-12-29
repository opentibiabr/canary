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
	#include <cstdint>
	#include <limits>
	#include <memory>
	#include <utility>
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

	// A big value kept on the heap. Copying the box copies the value.
	template <typename T>
	class Boxed {
	public:
		using Content = T;

		Boxed() :
			m_value(std::make_unique<T>()) { }
		Boxed(const Boxed &other) :
			m_value(std::make_unique<T>(*other)) { }
		Boxed(Boxed &&) noexcept = default;
		Boxed &operator=(const Boxed &other) {
			if (this != &other) {
				m_value = std::make_unique<T>(*other);
			}
			return *this;
		}
		Boxed &operator=(Boxed &&) noexcept = default;
		~Boxed() = default;

		T &operator*() {
			return *m_value;
		}
		const T &operator*() const {
			return *m_value;
		}

	private:
		std::unique_ptr<T> m_value;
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
