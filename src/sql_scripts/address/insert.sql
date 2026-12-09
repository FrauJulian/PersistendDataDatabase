INSERT INTO address (city_id, street_id, house_number, address_supplement)
VALUES (?1, ?2, ?3, ?4)
ON CONFLICT (street_id, house_number, address_supplement)
    DO UPDATE SET house_number = excluded.house_number
RETURNING id;
