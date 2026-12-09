DELETE
FROM partnership
WHERE ?1 IN (person_a_id, person_b_id);
