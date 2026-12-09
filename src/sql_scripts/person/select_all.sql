SELECT p.id, ln.name, p.social_security_number, p.id_card_number, p.main_address_id
FROM person p
         JOIN last_name ln ON ln.id = p.last_name_id
ORDER BY ln.name, p.id;
