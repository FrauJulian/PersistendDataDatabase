INSERT INTO first_name_period (person_id, start_date, end_date)
VALUES (?1, ?2, ?3)
RETURNING id;
