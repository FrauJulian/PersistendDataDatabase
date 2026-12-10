SELECT p.id, p.social_security_number, p.id_card_number, p.main_address_id, p.birth_date, p.gender_id
FROM person p
         LEFT JOIN last_name_period lp ON lp.person_id = p.id AND lp.end_date IS NULL
         LEFT JOIN last_name ln ON ln.id = lp.last_name_id
ORDER BY ln.name, p.id;
