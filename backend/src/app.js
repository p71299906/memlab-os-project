const express = require('express');
const cors = require('cors');
const bcrypt = require('bcryptjs');
const { pool } = require('./db');
const { requireAuth, signToken } = require('./auth');
const { runCore } = require('./core');

function createApp(options = {}) {
  const app = express();
  const db = options.db || pool;
  app.use(cors());
  app.use(express.json({ limit: '1mb' }));

  app.get('/health', async (_req, res) => {
    try {
      await db.query('SELECT 1');
      res.json({ status: 'ok', database: 'ok' });
    } catch {
      res.status(503).json({ error: { code: 'DATABASE_UNAVAILABLE', message: 'Database unavailable' } });
    }
  });

  app.post('/api/auth/register', async (req, res, next) => {
    try {
      const email = typeof req.body.email === 'string' ? req.body.email.trim().toLowerCase() : '';
      const password = typeof req.body.password === 'string' ? req.body.password : '';
      if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'A valid email is required' } });
      }
      if (password.length < 8) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'Password must be at least 8 characters' } });
      }
      const passwordHash = await bcrypt.hash(password, 10);
      const result = await db.query(
        'INSERT INTO users (email, password_hash) VALUES ($1, $2) RETURNING id, email',
        [email, passwordHash]
      );
      const user = result.rows[0];
      return res.status(201).json({ token: signToken(user), user });
    } catch (error) {
      if (error.code === '23505') {
        return res.status(409).json({ error: { code: 'EMAIL_EXISTS', message: 'Email already registered' } });
      }
      return next(error);
    }
  });

  app.post('/api/auth/login', async (req, res, next) => {
    try {
      const email = typeof req.body.email === 'string' ? req.body.email.trim().toLowerCase() : '';
      const password = typeof req.body.password === 'string' ? req.body.password : '';
      const result = await db.query('SELECT id, email, password_hash FROM users WHERE email = $1', [email]);
      const user = result.rows[0];
      if (!user || !(await bcrypt.compare(password, user.password_hash))) {
        return res.status(401).json({ error: { code: 'INVALID_CREDENTIALS', message: 'Invalid email or password' } });
      }
      return res.json({ token: signToken(user), user: { id: user.id, email: user.email } });
    } catch (error) {
      return next(error);
    }
  });

  app.post('/api/traces', requireAuth, async (req, res, next) => {
    try {
      const { name, mode, algorithm, memorySize, frameCount, pageSize, data } = req.body;
      if (!name || typeof name !== 'string') {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'name is required' } });
      }
      if (!['allocation', 'paging', 'replacement'].includes(mode)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'Invalid mode' } });
      }
      const allowedAlgorithms = {
        allocation: ['first', 'best', 'worst', 'next'],
        paging: ['page-table'],
        replacement: ['fifo', 'lru', 'optimal', 'clock']
      };
      if (!allowedAlgorithms[mode].includes(algorithm)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: `Invalid ${mode} algorithm` } });
      }
      if (mode === 'allocation' && (!Number.isInteger(data) || data <= 0)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'Allocation data must be a positive integer' } });
      }
      if (mode === 'paging' && (!Array.isArray(data) || data.length === 0 || data.some((value) => !Number.isInteger(value) || value < 0))) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'Paging data must be a non-empty array of addresses' } });
      }
      if (mode === 'replacement' && (!Array.isArray(data) || data.length === 0 || data.some((value) => !Number.isInteger(value) || value < 0))) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'Replacement data must be a non-empty array of page references' } });
      }
      if (mode === 'replacement' && (!Number.isInteger(frameCount) || frameCount <= 0)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'frameCount must be a positive integer' } });
      }
      if (mode === 'paging' && (!Number.isInteger(pageSize) || pageSize <= 0)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'pageSize must be a positive integer' } });
      }
      if (mode === 'allocation' && (!Number.isInteger(memorySize) || memorySize <= 0)) {
        return res.status(400).json({ error: { code: 'VALIDATION_ERROR', message: 'memorySize must be a positive integer' } });
      }

      const payload = {
        mode,
        algorithm,
        memory_size: memorySize,
        frame_count: frameCount,
        page_size: pageSize,
        addresses: mode === 'paging' ? data : undefined,
        reference_string: mode === 'replacement' ? data : undefined,
        request_size: mode === 'allocation' ? data : undefined
      };
      let coreResult;
      try {
        coreResult = await runCore(payload);
      } catch (error) {
        return res.status(503).json({ error: { code: 'CORE_UNAVAILABLE', message: error.message } });
      }
      if (!coreResult.ok) {
        return res.status(400).json({ error: { code: 'CORE_ERROR', message: coreResult.error } });
      }

      const insert = await db.query(
        `INSERT INTO traces (user_id, name, mode, algorithm, input_json, result_json)
         VALUES ($1, $2, $3, $4, $5, $6) RETURNING id, name, mode, algorithm, created_at`,
        [req.user.sub, name.trim(), mode, algorithm, payload, coreResult]
      );
      return res.status(201).json({ trace: insert.rows[0], result: coreResult });
    } catch (error) {
      return next(error);
    }
  });

  app.get('/api/traces', requireAuth, async (req, res, next) => {
    try {
      const result = await db.query(
        `SELECT id, name, mode, algorithm, created_at
         FROM traces WHERE user_id = $1 ORDER BY created_at DESC LIMIT 100`,
        [req.user.sub]
      );
      return res.json({ traces: result.rows });
    } catch (error) {
      return next(error);
    }
  });

  app.get('/api/traces/:id', requireAuth, async (req, res, next) => {
    try {
      const result = await db.query(
        `SELECT id, name, mode, algorithm, input_json, result_json, created_at
         FROM traces WHERE id = $1 AND user_id = $2`,
        [req.params.id, req.user.sub]
      );
      if (!result.rows[0]) {
        return res.status(404).json({ error: { code: 'NOT_FOUND', message: 'Trace not found' } });
      }
      return res.json({ trace: result.rows[0] });
    } catch (error) {
      return next(error);
    }
  });

  app.use((error, _req, res, _next) => {
    console.error(error);
    res.status(500).json({ error: { code: 'INTERNAL_ERROR', message: 'Unexpected server error' } });
  });
  return app;
}

module.exports = { createApp };
