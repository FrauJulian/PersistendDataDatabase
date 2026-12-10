UPDATE person
SET social_security_number = ?1,
    id_card_number         = ?2,
    main_address_id        = ?3,
    birth_date             = ?4,
    gender_id              = ?5
WHERE id = ?6;
