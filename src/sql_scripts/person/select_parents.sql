SELECT role_id, parent_id
FROM parent_child
WHERE child_id = ?1;
