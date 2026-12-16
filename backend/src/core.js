const { spawn } = require('node:child_process');
const path = require('node:path');

const CORE_PATH = process.env.MEMLAB_CORE_PATH ||
  path.resolve(__dirname, '../../core/memlab-core');

function runCore(payload, timeoutMs = 3000) {
  return new Promise((resolve, reject) => {
    const child = spawn(CORE_PATH, [], { stdio: ['pipe', 'pipe', 'pipe'] });
    let stdout = '';
    let stderr = '';
    let settled = false;

    const finish = (error) => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      child.kill('SIGKILL');
      reject(error);
    };

    const timer = setTimeout(() => finish(new Error('Memory core timed out')), timeoutMs);
    child.on('error', (error) => finish(error));
    child.stdout.on('data', (chunk) => { stdout += chunk; });
    child.stderr.on('data', (chunk) => { stderr += chunk; });
    child.on('close', (code, signal) => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      if (code !== 0) {
        return reject(new Error(`Memory core exited with ${code ?? signal}: ${stderr}`));
      }
      try {
        resolve(JSON.parse(stdout.trim()));
      } catch {
        reject(new Error('Memory core returned invalid JSON'));
      }
    });
    child.stdin.on('error', (error) => finish(error));
    child.stdin.end(JSON.stringify(payload));
  });
}

module.exports = { runCore, CORE_PATH };
