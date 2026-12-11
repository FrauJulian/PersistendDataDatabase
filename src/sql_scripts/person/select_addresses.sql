SELECT a.id, a.street, a.house_number, a.address_supplement, a.postal_code, a.city, a.country_code
FROM person_address pa
         JOIN address_overview a ON a.id = pa.address_id
WHERE pa.person_id = ?1
ORDER BY pa.is_main DESC, a.id;
