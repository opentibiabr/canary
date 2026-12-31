/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "lua/callbacks/events_callbacks.hpp"

#include "lib/di/container.hpp"

EventsCallbacks &EventsCallbacks::getInstance() {
	return inject<EventsCallbacks>();
}

bool EventsCallbacks::addCallback(const std::shared_ptr<EventCallback> &callback) {
	auto &registered = m_callbacks[static_cast<size_t>(callback->getType())];
	auto callbacks = registered ? std::make_shared<CallbackList>(*registered) : std::make_shared<CallbackList>();
	if (!callback->skipDuplicationCheck() && std::ranges::find(*callbacks, callback->getName(), &EventCallback::getName) != callbacks->end()) {
		return false;
	}

	g_logger().trace("Registering event callback: {}", callback->getName());
	const auto position = std::ranges::upper_bound(*callbacks, callback->getPriority(), std::ranges::greater {}, &EventCallback::getPriority);
	callbacks->insert(position, callback);
	registered = std::move(callbacks);
	return true;
}

void EventsCallbacks::clear() {
	m_callbacks.fill(nullptr);
}
