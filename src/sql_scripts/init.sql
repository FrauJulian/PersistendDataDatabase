CREATE TABLE IF NOT EXISTS country (
    id       INTEGER PRIMARY KEY,
    iso_code TEXT NOT NULL UNIQUE CHECK (length(iso_code) = 2)
) STRICT;

CREATE TABLE IF NOT EXISTS city (
    id         INTEGER PRIMARY KEY,
    name       TEXT    NOT NULL,
    country_id INTEGER NOT NULL REFERENCES country (id),
    UNIQUE (name, country_id)
) STRICT;

CREATE TABLE IF NOT EXISTS postal_code (
    id      INTEGER PRIMARY KEY,
    code    TEXT    NOT NULL,
    city_id INTEGER NOT NULL REFERENCES city (id),
    UNIQUE (code, city_id),
    UNIQUE (id, city_id)
) STRICT;

CREATE TABLE IF NOT EXISTS street (
    id      INTEGER PRIMARY KEY,
    name    TEXT    NOT NULL,
    city_id INTEGER NOT NULL REFERENCES city (id),
    UNIQUE (name, city_id),
    UNIQUE (id, city_id)
) STRICT;

CREATE TABLE IF NOT EXISTS address (
    id                 INTEGER PRIMARY KEY,
    city_id            INTEGER NOT NULL,
    street_id          INTEGER NOT NULL,
    postal_code_id     INTEGER NOT NULL,
    house_number       TEXT    NOT NULL,
    address_supplement TEXT    NOT NULL DEFAULT '',
    FOREIGN KEY (street_id, city_id)      REFERENCES street (id, city_id),
    FOREIGN KEY (postal_code_id, city_id) REFERENCES postal_code (id, city_id),
    UNIQUE (street_id, postal_code_id, house_number, address_supplement)
) STRICT;

CREATE TABLE IF NOT EXISTS first_name (
    id   INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
) STRICT;

CREATE TABLE IF NOT EXISTS last_name (
    id   INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
) STRICT;

CREATE TABLE IF NOT EXISTS parent_role (
    id   INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
) STRICT;

INSERT OR IGNORE INTO parent_role (id, name) VALUES (1, 'mother'), (2, 'father');

CREATE TABLE IF NOT EXISTS person (
    id                     INTEGER PRIMARY KEY,
    last_name_id           INTEGER NOT NULL REFERENCES last_name (id),
    social_security_number INTEGER NOT NULL UNIQUE CHECK (social_security_number BETWEEN 1000000000 AND 999999999999),
    id_card_number         TEXT NOT NULL UNIQUE CHECK (id_card_number <> '')
) STRICT;

CREATE TABLE IF NOT EXISTS person_first_name (
    person_id     INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    first_name_id INTEGER NOT NULL REFERENCES first_name (id),
    position      INTEGER NOT NULL CHECK (position >= 1),
    PRIMARY KEY (person_id, position),
    UNIQUE (person_id, first_name_id)
) STRICT;

CREATE TABLE IF NOT EXISTS person_address (
    person_id  INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    address_id INTEGER NOT NULL REFERENCES address (id),
    PRIMARY KEY (person_id, address_id)
) STRICT;

CREATE INDEX IF NOT EXISTS person_address_address_idx ON person_address (address_id);

CREATE TABLE IF NOT EXISTS parent_child (
    child_id  INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    role_id   INTEGER NOT NULL REFERENCES parent_role (id),
    parent_id INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    PRIMARY KEY (child_id, role_id),
    UNIQUE (child_id, parent_id),
    CHECK (child_id <> parent_id)
) STRICT;

CREATE INDEX IF NOT EXISTS parent_child_parent_idx ON parent_child (parent_id);

CREATE TABLE IF NOT EXISTS partnership (
    person_a_id INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    person_b_id INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    start_date  TEXT,
    end_date    TEXT,
    PRIMARY KEY (person_a_id, person_b_id),
    CHECK (person_a_id < person_b_id)
) STRICT;

CREATE INDEX IF NOT EXISTS partnership_b_idx ON partnership (person_b_id);

CREATE VIEW IF NOT EXISTS person_overview AS
SELECT p.id,
       (SELECT group_concat(name, ' ')
          FROM (SELECT f.name FROM person_first_name pf
                  JOIN first_name f ON f.id = pf.first_name_id
                 WHERE pf.person_id = p.id ORDER BY pf.position)) AS first_names,
       ln.name AS last_name,
       (SELECT parent_id FROM parent_child WHERE child_id = p.id AND role_id = 1) AS mother_id,
       (SELECT parent_id FROM parent_child WHERE child_id = p.id AND role_id = 2) AS father_id,
       (SELECT group_concat(child_id) FROM parent_child WHERE parent_id = p.id) AS child_ids,
       (SELECT group_concat(CASE WHEN person_a_id = p.id THEN person_b_id ELSE person_a_id END)
          FROM partnership WHERE p.id IN (person_a_id, person_b_id)) AS partner_ids
  FROM person p
  JOIN last_name ln ON ln.id = p.last_name_id;

CREATE VIEW IF NOT EXISTS address_overview AS
SELECT a.id,
       s.name AS street,
       a.house_number,
       a.address_supplement,
       pc.code AS postal_code,
       c.name AS city,
       co.iso_code AS country_code
  FROM address a
  JOIN street s       ON s.id  = a.street_id
  JOIN postal_code pc ON pc.id = a.postal_code_id
  JOIN city c         ON c.id  = a.city_id
  JOIN country co     ON co.id = c.country_id;
