# Several worlds with the same accounts

A server can have more than one world for the same players. Each world is another server process with its own database. The accounts,
with their premium time, coins, bans and sessions, exist only once, in the database of the main world.

With only one world there is nothing to configure, and the database does not change.

```text
database of the main world             database of an additional world
accounts, coins, bans, sessions        views of the tables of the main world
characters, houses, guilds, market     its own tables
```

## Create a world

All the databases must be in the same MySQL or MariaDB server. The database user of the additional world needs all privileges on both
databases. A host that gives only one database cannot have a second world.

MySQL 8 writes a binary log by default, and then only an administrator can create triggers. The new world needs them. If the server says
so at its first start, run this as the administrator of the database and start the server again:

```sql
SET PERSIST log_bin_trust_function_creators = 1;
```

In MariaDB, use `SET GLOBAL`. The new database is still empty at this point, so there is nothing to delete.

Use the same database user in all the worlds. With one user for each world, every user, also the one of the main world, needs `SELECT`
on the `players` table of all the other worlds. Without it, the store refuses every new character name, because it cannot be checked.

1. Update the main world and start it once.
2. Make a backup of the database of the main world.
3. Create an empty database. Do not import `schema.sql`.
4. Copy the server to another folder. In its `config.lua`, set:

   | Key | Value |
   | --- | --- |
   | `mysqlDatabase` | The new database |
   | `accountsDatabase` | The database of the main world |
   | `worldId` | The number of the world, from 1 to 32. It must not change later. |
   | `serverName` | Another name |
   | `gameProtocolPort`, `loginProtocolPort`, `statusProtocolPort` | Ports that the main world does not use |

5. Start it. The server creates the tables in the new database.

The tables are copies of the ones of the main world without the rows, so they also have what a website added to them. The new world
starts without players, guilds and houses. Only the gods of the main world get a new character there, with the same name. The server
refuses a database that has other tables. If the first start fails while it creates the world, delete the new database and create it
again. If it fails later, for example because the map does not load, the world is ready: keep the database and fix the problem.

In the database of the main world, the server adds a row `world_schema:<id>` to `server_config` and removes the foreign keys from the
bans to the characters, because a character of any world can ban an account. To remove a world and use its number again, delete that
row and the database. The main world needs no change in its `config.lua`.

The login server and the website must also know the new world. Until then, players see only the main one.

## What is shared

The shared tables are in `SHARED_TABLES` of `src/database/world_schema.cpp`: `accounts`, `account_bans`, `account_ban_history`,
`account_sessions`, `account_vipgroups`, `coins_transactions`, `ip_bans` and `store_history`. Any other table belongs to one world. The
VIP list belongs to a world, and its groups to the account.

- The generated ids of the characters of world `N` start after `N` times 10,000,000. So an id in a shared table, such as the character
  that made a ban, is of one world only.
  When the main world has imported characters with such ids, the server asks for another `worldId`.
- The store refuses the new name of a character when another world uses it. Two players who buy the same name in two worlds in the
  same instant can both get it.
- The limit of characters of an account online at the same time counts one world.
- An additional world does not clear the sessions when it starts, and does not move old bans to the history. The main world does it.
- The character auctions work only in the main world. An additional one does not open them, whatever its `config.lua` says.
- `/ban` removes a player who is online in the same world. In another world, the ban counts from the next login.

## Updates

Start the main world with the new version first, then the others. A world refuses to start when the main one still misses a migration.

Each world runs the migrations in its own database. A statement of `db.query` that changes a shared table is ignored in an additional
world, because the main one already ran it. When the migrations end, the server creates the views again, so they have the new columns.

A website that adds columns or tables of characters after the world exists must add them to the database of each world.

For who writes a migration:

- Change the database only with `db.query`, one table in each statement. An additional world refuses an `UPDATE`,
  `DELETE`, `DROP`, `RENAME` or `WITH` that uses a shared table together with others: it does not start and shows the statement. To
  read another table, use a subquery. The statements after the refused one do not run, and the corrected migration runs again from
  its first statement.
- A new table with data of the account, and not of a character, must be added to `SHARED_TABLES`.
- A shared table must not have a foreign key to a table of a world.
- A foreign key of a new table of a world to `accounts` fails in an additional world, where `accounts` is a view. Leave it out,
  or create it only when `accountsDatabase` is empty.
- A migration can use `ALTER TABLE` in a shared table: the main world runs it and the others skip it.
- The scripts of the game run in every world, and `TRUNCATE` does not work in a view. To empty a shared table, they use `DELETE`.

## Remove a world

Stop its server, delete its database, and delete its row `world_schema:<id>` from `server_config` in the main world.
