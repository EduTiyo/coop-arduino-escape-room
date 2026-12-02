import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

test('controles referenciados pelo jogo existem e nao ha IDs duplicados no HTML', () => {
  const html = readFileSync(new URL('../web/index.html', import.meta.url), 'utf8');
  const script = readFileSync(new URL('../web/app.js', import.meta.url), 'utf8');
  const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);
  assert.equal(ids.length, new Set(ids).size);
  for (const [, id] of script.matchAll(/\$\('([^']+)'\)/g)) assert.ok(ids.includes(id), `Falta elemento ${id}`);
  assert.ok(!html.includes('id="sequence"')); // a ordem nao e estampada como lista
});

test('botoes de voltar ao menu enviam POST para reiniciar a partida', async () => {
  const { runInNewContext } = await import('node:vm');
  const script = readFileSync(new URL('../web/app.js', import.meta.url), 'utf8');
  const elements = { error: { hidden: true }, reset: {}, 'result-menu': {} };
  const calls = [];
  const context = {
    $: id => elements[id], cancelPresentation() {},
    fetch: async (path, options) => {
      calls.push({ path, method: options?.method || 'GET' });
      const ok = path === '/api/reset' && options?.method === 'POST';
      return { ok, json: async () => ok ? { phase: 'idle' } : { error: 'Arquivo nao encontrado.' } };
    }
  };
  // Executa a funcao de requisicao e os handlers reais dos dois botoes.
  const request = script.slice(script.indexOf('async function request('), script.indexOf('const time ='));
  const handlers = script.split('\n').find(line => line.startsWith("$('reset').onclick ="));
  runInNewContext(request + '\n' + handlers, context);
  for (const id of ['reset', 'result-menu']) {
    await elements[id].onclick({});
    assert.equal(calls.at(-1).path, '/api/reset');
    assert.equal(calls.at(-1).method, 'POST', `${id} precisa usar POST para nao receber Arquivo nao encontrado`);
    assert.equal(elements.error.hidden, true);
  }
});
