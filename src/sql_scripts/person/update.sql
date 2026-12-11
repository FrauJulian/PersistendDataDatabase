UPDATE person
SET social_security_number = ?1,
    id_card_number         = ?2,
    birth_date             = ?3,
    gender_id              = ?4
WHERE id = ?5;
