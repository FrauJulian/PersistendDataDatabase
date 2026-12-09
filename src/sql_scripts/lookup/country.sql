INSERT INTO country (iso_code)
VALUES (?1)
ON CONFLICT (iso_code) DO UPDATE SET iso_code = excluded.iso_code
RETURNING id;
