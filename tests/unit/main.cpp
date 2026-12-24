/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019-2023 OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "config/configmanager.hpp"
#include "database/database.hpp"
#include "lib/di/container.hpp"
#include "lib/logging/in_memory_logger.hpp"

int main(int argc, char** argv) {
	::testing::InitGoogleTest(&argc, argv);

	// Never destroyed: singletons torn down at process exit still resolve services from it.
	static auto &injector = *new di::extension::injector<> {};
	InMemoryLogger::install(injector);
	DI::setTestContainer(&injector);

	(void)g_logger();
	(void)g_configManager();
	(void)g_database();

	return RUN_ALL_TESTS();
}
