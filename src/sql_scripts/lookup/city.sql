INSERT INTO city (postal_code, name, country_id)
VALUES (?1, ?2, ?3)
ON CONFLICT (postal_code, name, country_id) DO UPDATE SET name = excluded.name
RETURNING id;
