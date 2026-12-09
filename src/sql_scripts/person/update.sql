UPDATE person
SET last_name_id           = ?1,
    social_security_number = ?2,
    id_card_number         = ?3,
    main_address_id        = ?4
WHERE id = ?5;
