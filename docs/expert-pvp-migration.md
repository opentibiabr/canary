# Upgrading and rolling back Expert PvP

Both datapacks require migration 60 even when Expert PvP is disabled.
Stop all writers and back up the full database before upgrading. Keep the
matching binary and datapack with the backup. Verify that the backup restores
on an isolated database before allowing players back online.

After migration, check that `SHOW COLUMNS FROM player_kills LIKE 'weight'`
returns a non-null DOUBLE with default 1. If startup fails, check ALTER
permissions and the migration log. Repair the migration before reopening.
A successful query with zero kills is valid. A failed query blocks login.

## Rollback

An older server deletes and reinserts kills without their weights. A single
save can permanently turn fractional frags into full frags.

1. Stop every writer and revoke the old server's access to the upgraded
   database. Snapshot the upgraded database while it is offline.
2. Restore the pre-upgrade backup into a separate database. Point the old
   server only at that restored database using a separate database account.
   Verify the schema version and kill counts before starting it.
3. This rollback loses progress since the backup on the restored server.
   If that is unacceptable, keep the server offline and fix forward.
   To resume the upgraded state, use the upgraded snapshot and a compatible
   binary together. Changes made on the rollback database will not carry over.
