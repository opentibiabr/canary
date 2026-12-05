# Wizard Progression

## Contrato de domínio

A progressão Wizard é formada por quatro contextos independentes e complementares:

- **READING** entrega Magical Knowledge global, Spell Knowledge, Recipe Knowledge e informações.
- **EXPLORATION** entrega descobertas e conhecimento que pode não existir em livros.
- **COMBAT** desenvolve Skill Combat e Spell Mastery depois que a magia foi aprendida.
- **BREWING** desenvolve a maestria específica de cada receita.

Não existe cooldown de XP de maestria, descanso obrigatório ou cronômetro que force alternância de atividade. O balanceamento de longo prazo vem dos requisitos e das fontes permitidas pelo conteúdo.

## Skills globais e progresso por magia

As skills globais continuam sendo `MAGICAL_POWER`, `MAGICAL_CONTROL`, `MAGICAL_KNOWLEDGE` e `SKILL_COMBAT`, todas em `1..100`.

Cada linha de `player_wizard_spells` armazena:

```text
player_id, spell_id, knowledge, learned, mastery, mastery_xp,
knowledge_sources, uses
```

`MAGICAL_KNOWLEDGE`, `knowledge` da magia e `mastery` são domínios distintos. Alterar knowledge nunca altera mastery, XP, uses ou learned. Knowledge suficiente apenas torna a magia aprendível; `WizardLearningSystem` é a única transição normal para `learned=true`.

Os estados de apresentação são derivados:

- `UNKNOWN`: knowledge zero e não aprendida;
- `DISCOVERED`: knowledge parcial e não aprendida;
- `LEARNABLE`: todos os requisitos atendidos e não aprendida;
- `LEARNED`: learned verdadeiro;
- `MASTERED`: learned verdadeiro e mastery no máximo.

## Definição data-driven

Cada entrada de `data/wizard/spells.json` contém:

```json
{
  "progression": {
    "knowledgeRequired": 100,
    "magicalKnowledgeRequired": 20,
    "acquisitionProfile": "HYBRID",
    "allowedKnowledgeSources": ["READING", "EXPLORATION", "ADMIN", "SYSTEM"],
    "requiredKnowledgeSources": []
  }
}
```

Perfis válidos: `ACADEMIC`, `EXPLORATION`, `HYBRID`, `SECRET` e `FORBIDDEN`. Sources de spell válidos: `READING`, `EXPLORATION`, `ADMIN` e `SYSTEM`. `COMBAT` deliberadamente não é source de knowledge. Uma magia exploration-only omite `READING`; uma magia acadêmica omite `EXPLORATION`; uma híbrida permite ambas. `requiredKnowledgeSources` registra requisitos históricos adicionais sem aprender automaticamente.

Ignis usa metadata de desenvolvimento nesta sprint e não estabelece lore final.

## Knowledge e Learning

`WizardKnowledgeSystem` expõe `addKnowledge`, `setKnowledge`, `getKnowledge` e validação de source. O valor é limitado por `progression.json`; o bitmask `knowledge_sources` registra as origens que efetivamente contribuíram. A API é o ponto de conexão da Sprint 4 para livros, scrolls, placas, objetos, locais, observação e investigação.

`WizardLearningSystem` retorna códigos de domínio, não mensagens: spell inexistente, já aprendida, não aprendível, knowledge insuficiente, Magical Knowledge insuficiente, source obrigatório ausente ou sucesso. A camada Lua converte esses códigos em texto para `!wlearn`.

O comando administrativo `/wlearn <player>, <spell>` continua sendo um bypass explícito e separado do fluxo do jogador.

## Spell Mastery

`WizardMasterySystem` usa XP cumulativo e uma curva em bandas. O threshold de um nível é a soma de `níveis_da_banda * xpPerLevel` até o nível desejado. A configuração inicial resulta em:

| Nível | XP cumulativo |
| ---: | ---: |
| 20 | 1.000 |
| 50 | 4.750 |
| 80 | 13.750 |
| 95 | 25.000 |
| 100 | 32.500 |

O setter administrativo de mastery sincroniza `mastery_xp` com o threshold do nível. XP e nível são saturados no máximo.

### Uso significativo

`uses` aumenta quando um cast aceito é efetivamente processado e consome seus recursos, mesmo que o tile esteja vazio ou todos desviem. Mastery XP só é concedido no impacto quando ao menos um alvo válido sofre alteração real de vida.

```text
xpPorCast = baseXp + min(alvosAfetados - 1, bonusTargetCap) * additionalTargetBonus
```

Com os valores iniciais, 1 alvo rende 10 XP, 2 rendem 12 XP e 4 ou mais rendem no máximo 16 XP. A concessão acontece uma vez depois do loop de criaturas. Tile vazio, dodge total, PZ, LOS, range, mana, recovery ou qualquer rejeição rendem zero. Não há throttle por tempo: usos válidos consecutivos continuam progredindo.

## Scaling de execução

O dano base continua sendo escalado por Magical Power. Depois disso, `WizardSpellEffectScalingSystem` aplica:

```text
bonus = min(
  control/100 * controlMaxPotencyBonus
  + mastery/100 * masteryMaxPotencyBonus,
  maxCombinedPotencyBonus
)
potency = floor(basePowerScaledEffect * (1 + bonus))
```

Os caps iniciais são 10% de Control, 15% de Mastery e 20% combinados. Power continua sendo o único responsável pela área progressiva; Mastery e Control não alteram Position, aim, tracking, `maxSquares` ou trajetória.

Mana usa `ceil(baseCost * (1 - capped(controlReduction + masteryReduction)))`, com mínimo absoluto 1. Recovery usa a mesma composição limitada e nunca fica abaixo de `minimumMs`. Skill Combat e Mastery refinam cast time dentro do cap existente, sem autoaim.

## Configuração e startup

`data/wizard/progression.json` centraliza limites, curvas, XP por uso, mana, recovery e caps de efeitos. O loader rejeita limites invertidos, XP não positivo, bandas vazias/sobrepostas/não progressivas, curva sem cobertura até o máximo e caps negativos ou fora do domínio. Falha de configuração impede o carregamento do Wizard Magic com erro explícito.

## Persistência e migração

A migration 61 adiciona `mastery_xp BIGINT UNSIGNED NOT NULL DEFAULT 0` e `knowledge_sources SMALLINT UNSIGNED NOT NULL DEFAULT 0`. Para registros antigos com mastery, o backfill calcula o XP cumulativo correspondente à curva inicial da Sprint 3; assim nenhum nível existente é perdido. Novos saves persistem knowledge, learned, mastery, mastery XP, source mask e uses.

## Comandos

Jogador:

- `!wlearn <spell>` tenta o aprendizado real;
- `!wprogress <spell>` consulta requisitos, learnability, learned, mastery, XP e uses.

GOD:

- `/wskill <player>, <skill>, <value>`;
- `/wlearn <player>, <spell>`;
- `/wknowledge <player>, <spell>, <value>`;
- `/wmastery <player>, <spell>, <value>`;
- `/wspellinfo <player>, <spell>`.

## Extensão para discovery

Fontes concretas não são implementadas nesta sprint. A Sprint 4 poderá chamar o serviço central e persistir estado de discovery por jogador. Objetos pessoais ou temporários podem, portanto, desaparecer para um jogador sem afetar a disponibilidade para outros, sem acoplar essa regra ao registry de spells.

## Sprint 5: Progressão Global das 4 Skills, Arquétipos e Modo 100% Wizard

### Evolução orgânica das 4 skills globais

As 4 skills globais (`MAGICAL_POWER`, `MAGICAL_CONTROL`, `MAGICAL_KNOWLEDGE` e `SKILL_COMBAT`) evoluem em `1..100` usando uma curva cumulativa configurável em `data/wizard/progression.json` (`globalSkillCurve`), gerida por `WizardSkillProgressionSystem`:

| Nível | XP cumulativo |
| ---: | ---: |
| 1 | 0 |
| 20 | 1.900 |
| 50 | 9.400 |
| 80 | 27.400 |
| 95 | 49.900 |
| 100 | 64.900 |

Fontes orgânicas de XP (`globalSkillXp`, sem cooldown temporal):

- **Combate efetivo (`WizardSpellCaster::impact`):** após alteração real de vida em ao menos um alvo, concede XP para `MAGICAL_POWER` (escalado por alvos adicionais até `bonusTargetCap`), `MAGICAL_CONTROL` e `SKILL_COMBAT`. Batalhas contra jogadores (PvP) aplicam `pvpBonusMultiplier` (`1.5x`) em Power e Combat. Tile vazio, dodge e rejeições concedem zero.
- **Alquimia (`WizardBrewingSystem::brew`):** cada preparo válido concede XP de `MAGICAL_CONTROL`.
- **Descobertas (`WizardDiscoverySystem`):** cada descoberta concluída concede XP orgânico de `MAGICAL_KNOWLEDGE` (`READING` ou `EXPLORATION`), além de suportar rewards explícitos `MAGICAL_KNOWLEDGE_XP` dentro da mesma transação MariaDB.
- **Aprendizado (`WizardLearningSystem` / `WizardRecipeLearningSystem`):** aprender uma nova magia ou receita concede XP de `MAGICAL_KNOWLEDGE`.

### Afinidades / Arquétipos emergentes (`WizardAffinity`)

Sem travar o jogador em vocações rígidas, `!waffinity <opção>` permite escolher um foco de construção (`NONE`, `ARCHMAGE`, `OVERLORD`, `ALCHEMIST`, `DUELIST`) configurado em `progression.json`:

- **ARCHMAGE:** bônus de XP em `Magical Knowledge` (+20%) e `Magical Control` (+10%), +2% potência de magia e +3% redução de mana.
- **OVERLORD:** bônus de XP em `Magical Power` (+25%) e +5% potência ofensiva.
- **ALCHEMIST:** bônus de XP em `Magical Control` (+20%) e `Brewing Mastery` (+25%), +5 pontos na qualidade das poções (limitada a `0..100`).
- **DUELIST:** bônus de XP em `Skill Combat` (+25%) e `Spell Mastery` (+15%), +5% redução de `castTime`.

### Modo 100% Wizard e Mana Máxima

- `wizardModeOnly = true` em `config.lua` bloqueia a conjuração de magias instantâneas e runas tradicionais do Tibia para jogadores normais (preservando bypass de GOD com `IgnoreSpellCheck`).
- `Player::syncWizardMaxMana()` conecta `WizardManaSystem::calculateMaxMana` diretamente ao `manaMax` do personagem no login e sempre que `MAGICAL_POWER` ou `MAGICAL_CONTROL` mudam.

### Persistência (Migration 63)

A migration `63.lua` adiciona `magical_power_xp`, `magical_control_xp`, `magical_knowledge_xp`, `skill_combat_xp` e `wizard_affinity` em `player_wizard_skills`, com backfill determinístico para skills já existentes acima do nível 1. `schema.sql` foi alinhado com `db_version = 63` e as mesmas colunas.
