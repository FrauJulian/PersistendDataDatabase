SELECT CASE WHEN person_a_id = ?1 THEN person_b_id ELSE person_a_id END,
       start_date,
       end_date
FROM partnership
WHERE ?1 IN (person_a_id, person_b_id);
