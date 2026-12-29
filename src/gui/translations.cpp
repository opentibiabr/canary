/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/translations.hpp"

#ifndef USE_PRECOMPILED_HEADERS
	#include <array>
#endif

namespace gui {
	namespace {
		struct Translation {
			Text text;
			std::array<const char*, static_cast<size_t>(Language::Last)> languages;
		};

		// In the order of the enumeration, which the check below enforces.
		constexpr std::array<Translation, static_cast<size_t>(Text::Last)> Translations { {
			{ Text::Starting, { "Starting", "Iniciando" } },
			{ Text::Online, { "Online", "Online" } },
			{ Text::Closed, { "Closed", "Fechado" } },
			{ Text::Maintenance, { "Maintenance", "Manutenção" } },
			{ Text::ShuttingDown, { "Shutting down", "Desligando" } },
			{ Text::FailedToStart, { "Failed to start", "Falha ao iniciar" } },
			{ Text::FailedToStartHint, { "Fix the errors in the log and start again.", "Corrija os erros do log e inicie de novo." } },
			{ Text::Uptime, { "Uptime", "Tempo ativo" } },
			{ Text::Players, { "Players", "Jogadores" } },
			{ Text::PlayersValue, { "{} (record {})", "{} (recorde {})" } },
			{ Text::Monsters, { "Monsters", "Monstros" } },
			{ Text::Npcs, { "NPCs", "NPCs" } },
			{ Text::Save, { "Save", "Salvar" } },
			{ Text::ReloadMenu, { "Reload...", "Recarregar..." } },
			{ Text::ReloadDisabled, { "Set allowReload = true in config.lua to use it", "Para usar, defina allowReload = true no config.lua" } },
			{ Text::Reload, { "Reload", "Recarregar" } },
			{ Text::ReloadQuestion, { "Reload {}?\n\nThe server is saved first and the game stops while it loads.", "Recarregar {}?\n\nO servidor é salvo antes, e o jogo para enquanto carrega." } },
			{ Text::BroadcastMenu, { "Broadcast...", "Enviar aviso..." } },
			{ Text::Broadcast, { "Broadcast", "Enviar aviso" } },
			{ Text::BroadcastMessage, { "Message to the {} player(s) online", "Mensagem para os jogadores online ({})" } },
			{ Text::SendToAll, { "Send to all", "Enviar a todos" } },
			{ Text::OpenServer, { "Open server", "Abrir servidor" } },
			{ Text::CloseServer, { "Close server", "Fechar servidor" } },
			{ Text::CloseServerQuestion, { "Close the server to players?\n\n{} player(s) online will be disconnected, except staff.\nThe server keeps running and can be opened again.", "Fechar o servidor para os jogadores?\n\nOs jogadores online ({}) serão desconectados, exceto a staff.\nO servidor continua rodando e pode ser aberto de novo." } },
			{ Text::ShutDown, { "Shut down", "Desligar" } },
			{ Text::ShutDownQuestion, { "Shut the server down?\n\n{} player(s) online will be disconnected.\nThe server is saved before it closes.", "Desligar o servidor?\n\nOs jogadores online ({}) serão desconectados.\nO servidor é salvo antes de fechar." } },
			{ Text::Exit, { "Exit", "Sair" } },
			{ Text::Saved, { "Saved {}", "Salvo {}" } },
			{ Text::SaveStarted, { "Save started {}", "Salvando {}" } },
			{ Text::SaveFailed, { "Save failed {}", "Falha ao salvar {}" } },
			{ Text::Reloaded, { "Reloaded {}", "Recarregado {}" } },
			{ Text::ReloadFailed, { "Reload failed {}", "Falha ao recarregar {}" } },
			{ Text::MessageSent, { "Message sent {}", "Aviso enviado {}" } },
			{ Text::Cancel, { "Cancel", "Cancelar" } },
			{ Text::DoNotAskAgain, { "Don't ask again", "Não perguntar novamente" } },
			{ Text::SearchLog, { "Search the log", "Buscar no log" } },
			{ Text::Debug, { "Debug", "Debug" } },
			{ Text::Info, { "Info", "Info" } },
			{ Text::Warning, { "Warning", "Aviso" } },
			{ Text::Error, { "Error", "Erro" } },
			{ Text::Follow, { "Follow", "Seguir" } },
			{ Text::FollowHint, { "Keeps the newest lines in view.\nScrolling up pauses it until you go back to the end.\nSelecting text pauses it until you click the log.", "Mantém as linhas mais novas à vista.\nRolar para cima pausa até você voltar ao fim.\nSelecionar texto pausa até você clicar no log." } },
			{ Text::Log, { "Log", "Log" } },
			{ Text::NoMatchingLines, { "No lines match the search and the filters.", "Nenhuma linha corresponde à busca e aos filtros." } },
			{ Text::Copy, { "Copy", "Copiar" } },
			{ Text::SelectAll, { "Select all", "Selecionar tudo" } },
			{ Text::Clear, { "Clear", "Limpar" } },
			{ Text::OpenLogFile, { "Open file", "Abrir arquivo" } },
			{ Text::Player, { "Player", "Jogador" } },
			{ Text::Level, { "Level", "Nível" } },
			{ Text::Vocation, { "Vocation", "Vocação" } },
			{ Text::Position, { "Position", "Posição" } },
			{ Text::Settings, { "Settings", "Opções" } },
			{ Text::Language, { "Language", "Idioma" } },
			{ Text::LanguageAutomatic, { "Automatic (Windows)", "Automático (Windows)" } },
			{ Text::Theme, { "Theme", "Tema" } },
			{ Text::ThemeDark, { "Dark", "Escuro" } },
			{ Text::ThemeLight, { "Light", "Claro" } },
			{ Text::Layout, { "Layout", "Layout" } },
			{ Text::LayoutPanels, { "Panels", "Painéis" } },
			{ Text::LayoutSidebar, { "Sidebar", "Barra lateral" } },
			{ Text::AskBeforeReload, { "Ask before reloading", "Perguntar antes de recarregar" } },
			{ Text::AskBeforeClose, { "Ask before closing the server", "Perguntar antes de fechar o servidor" } },
			{ Text::ShutDownAlwaysAsks, { "Shutting down always asks.", "Desligar sempre pergunta." } },
			{ Text::SettingsNotSaved, { "The settings could not be saved and only last until the server closes.", "Não foi possível salvar as opções; elas valem só até o servidor fechar." } },
			{ Text::Done, { "Done", "Pronto" } },
		} };

		consteval bool isComplete() {
			for (size_t index = 0; index < Translations.size(); ++index) {
				if (static_cast<size_t>(Translations[index].text) != index) {
					return false;
				}
				for (const auto* text : Translations[index].languages) {
					if (!text || !*text) {
						return false;
					}
				}
			}
			return true;
		}
		static_assert(isComplete(), "A text is missing, out of order or not translated");
	}

	const char* translate(Language language, Text text) {
		return Translations[static_cast<size_t>(text)].languages[static_cast<size_t>(language)];
	}
}
