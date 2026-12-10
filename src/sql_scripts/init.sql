CREATE TABLE IF NOT EXISTS country (
    id       INTEGER PRIMARY KEY,
    iso_code TEXT NOT NULL UNIQUE CHECK (length(iso_code) = 2)
) STRICT;

CREATE TABLE IF NOT EXISTS city (
    id          INTEGER PRIMARY KEY,
    postal_code TEXT    NOT NULL CHECK (postal_code <> ''),
    name        TEXT    NOT NULL CHECK (name <> ''),
    country_id  INTEGER NOT NULL REFERENCES country (id),
    UNIQUE (postal_code, name, country_id)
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
    house_number       TEXT    NOT NULL,
    address_supplement TEXT    NOT NULL DEFAULT '',
    FOREIGN KEY (street_id, city_id) REFERENCES street (id, city_id),
    UNIQUE (street_id, house_number, address_supplement)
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

CREATE TABLE IF NOT EXISTS gender (
    id   INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE
) STRICT;

INSERT OR IGNORE INTO gender (id, name)
VALUES (1, 'male'), (2, 'female'), (3, 'diverse'), (4, 'inter'), (5, 'open'), (6, 'not_stated');

CREATE TABLE IF NOT EXISTS person (
    id                     INTEGER PRIMARY KEY,
    social_security_number INTEGER NOT NULL UNIQUE CHECK (social_security_number BETWEEN 1000000000 AND 999999999999),
    id_card_number         TEXT NOT NULL UNIQUE CHECK (id_card_number <> ''),
    birth_date             TEXT CHECK (birth_date IS NULL OR birth_date = date(birth_date)),
    gender_id              INTEGER NOT NULL REFERENCES gender (id),
    main_address_id        INTEGER NOT NULL,
    FOREIGN KEY (id, main_address_id) REFERENCES person_address (person_id, address_id) DEFERRABLE INITIALLY DEFERRED
) STRICT;

CREATE TABLE IF NOT EXISTS first_name_period (
    id         INTEGER PRIMARY KEY,
    person_id  INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    start_date TEXT CHECK (start_date IS NULL OR start_date = date(start_date)),
    end_date   TEXT CHECK (end_date IS NULL OR end_date = date(end_date)),
    CHECK (start_date IS NULL OR end_date IS NULL OR start_date <= end_date)
) STRICT;

CREATE INDEX IF NOT EXISTS first_name_period_person_idx ON first_name_period (person_id);
CREATE UNIQUE INDEX IF NOT EXISTS first_name_period_current_idx ON first_name_period (person_id) WHERE end_date IS NULL;

CREATE TABLE IF NOT EXISTS first_name_period_name (
    period_id     INTEGER NOT NULL REFERENCES first_name_period (id) ON DELETE CASCADE,
    first_name_id INTEGER NOT NULL REFERENCES first_name (id),
    position      INTEGER NOT NULL CHECK (position >= 1),
    PRIMARY KEY (period_id, position),
    UNIQUE (period_id, first_name_id)
) STRICT;

CREATE TABLE IF NOT EXISTS last_name_period (
    id           INTEGER PRIMARY KEY,
    person_id    INTEGER NOT NULL REFERENCES person (id) ON DELETE CASCADE,
    last_name_id INTEGER NOT NULL REFERENCES last_name (id),
    start_date   TEXT CHECK (start_date IS NULL OR start_date = date(start_date)),
    end_date     TEXT CHECK (end_date IS NULL OR end_date = date(end_date)),
    CHECK (start_date IS NULL OR end_date IS NULL OR start_date <= end_date)
) STRICT;

CREATE INDEX IF NOT EXISTS last_name_period_person_idx ON last_name_period (person_id);
CREATE UNIQUE INDEX IF NOT EXISTS last_name_period_current_idx ON last_name_period (person_id) WHERE end_date IS NULL;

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
       (SELECT group_concat(f.name, ' ' ORDER BY n.position)
          FROM first_name_period fp
          JOIN first_name_period_name n ON n.period_id = fp.id
          JOIN first_name f ON f.id = n.first_name_id
         WHERE fp.person_id = p.id AND fp.end_date IS NULL) AS first_names,
       (SELECT ln.name
          FROM last_name_period lp
          JOIN last_name ln ON ln.id = lp.last_name_id
         WHERE lp.person_id = p.id AND lp.end_date IS NULL) AS last_name,
       p.birth_date,
       p.gender_id,
       (SELECT parent_id FROM parent_child WHERE child_id = p.id AND role_id = 1) AS mother_id,
       (SELECT parent_id FROM parent_child WHERE child_id = p.id AND role_id = 2) AS father_id,
       (SELECT group_concat(child_id) FROM parent_child WHERE parent_id = p.id) AS child_ids,
       (SELECT group_concat(CASE WHEN person_a_id = p.id THEN person_b_id ELSE person_a_id END)
          FROM partnership WHERE p.id IN (person_a_id, person_b_id)) AS partner_ids
  FROM person p;

CREATE VIEW IF NOT EXISTS address_overview AS
SELECT a.id,
       s.name AS street,
       a.house_number,
       a.address_supplement,
       c.postal_code,
       c.name AS city,
       co.iso_code AS country_code
  FROM address a
  JOIN street s       ON s.id  = a.street_id
  JOIN city c         ON c.id  = a.city_id
  JOIN country co     ON co.id = c.country_id;

PRAGMA user_version = 2;
