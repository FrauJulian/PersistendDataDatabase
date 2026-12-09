SELECT f.name
FROM person_first_name pf
         JOIN first_name f ON f.id = pf.first_name_id
WHERE pf.person_id = ?1
ORDER BY pf.position;
