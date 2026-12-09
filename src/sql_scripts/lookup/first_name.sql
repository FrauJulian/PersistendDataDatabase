INSERT INTO first_name (name)
VALUES (?1)
ON CONFLICT (name) DO UPDATE SET name = excluded.name
RETURNING id;
