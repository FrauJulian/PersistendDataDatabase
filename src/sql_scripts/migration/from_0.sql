INSERT INTO person (id, social_security_number, id_card_number, gender_id, main_address_id)
SELECT id, social_security_number, id_card_number, 6, main_address_id
FROM person_old;

INSERT INTO first_name_period (id, person_id)
SELECT id, id
FROM person_old;

INSERT INTO first_name_period_name (period_id, first_name_id, position)
SELECT person_id, first_name_id, position
FROM person_first_name;

INSERT INTO last_name_period (person_id, last_name_id)
SELECT id, last_name_id
FROM person_old;

DROP TABLE person_first_name;
DROP TABLE person_old;
