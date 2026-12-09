UPDATE address
SET city_id            = ?1,
    street_id          = ?2,
    house_number       = ?3,
    address_supplement = ?4
WHERE id = ?5;
