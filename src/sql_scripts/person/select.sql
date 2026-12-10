SELECT p.id, p.social_security_number, p.id_card_number, p.main_address_id, p.birth_date, p.gender_id
FROM person p
WHERE p.id = ?1;
