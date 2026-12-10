SELECT ln.name, lp.start_date, lp.end_date
FROM last_name_period lp
         JOIN last_name ln ON ln.id = lp.last_name_id
WHERE lp.person_id = ?1
ORDER BY lp.end_date IS NOT NULL, lp.end_date DESC, lp.id;
