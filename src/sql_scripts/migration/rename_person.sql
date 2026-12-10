DROP VIEW IF EXISTS person_overview;
PRAGMA legacy_alter_table = ON;
ALTER TABLE person RENAME TO person_old;
PRAGMA legacy_alter_table = OFF;
