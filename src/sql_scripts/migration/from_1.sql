INSERT INTO person (id, social_security_number, id_card_number, birth_date, gender_id, main_address_id)
SELECT id,
       social_security_number,
       id_card_number,
       birth_date,
       CASE gender WHEN 'M' THEN 1 WHEN 'F' THEN 2 WHEN 'X' THEN 3 ELSE 6 END,
       main_address_id
FROM person_old;

DROP TABLE person_old;
