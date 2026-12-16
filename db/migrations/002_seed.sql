INSERT INTO users (email, password_hash)
VALUES ('demo@memlab.local', '$2b$10$OR.wErhCxsST9F2DtRkTP.otdt3TWDFCERyyl6EqIDQpxSi3Mf5re')
ON CONFLICT (email) DO NOTHING;
