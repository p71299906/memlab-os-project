const test = require('node:test');
const assert = require('node:assert/strict');
const { runCore } = require('../src/core');

test('C core runs allocation request', async () => {
  const result = await runCore({
    mode: 'allocation',
    algorithm: 'first',
    memory_size: 100,
    request_size: 30
  });
  assert.equal(result.ok, true);
  assert.equal(result.mode, 'allocation');
  assert.equal(result.allocated, true);
});

test('C core runs FIFO replacement request', async () => {
  const result = await runCore({
    mode: 'replacement',
    algorithm: 'fifo',
    frame_count: 3,
    reference_string: [7, 0, 1, 2, 0, 3]
  });
  assert.equal(result.ok, true);
  assert.equal(result.faults, 5);
});
