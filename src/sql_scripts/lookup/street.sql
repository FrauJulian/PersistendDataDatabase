INSERT INTO street (name, city_id)
VALUES (?1, ?2)
ON CONFLICT (name, city_id) DO UPDATE SET name = excluded.name
RETURNING id;
