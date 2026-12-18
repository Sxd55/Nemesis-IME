// A small, local MCP client for the installed REA server. Never executes targets.
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import readline from 'node:readline';

const packageRoot = 'C:/Users/24122/AppData/Roaming/npm/node_modules/rea-agents';
const { Client } = await import(pathToFileURL(`${packageRoot}/node_modules/@modelcontextprotocol/client/dist/index.mjs`));
const { StdioClientTransport } = await import(pathToFileURL(`${packageRoot}/node_modules/@modelcontextprotocol/client/dist/stdio.mjs`));
const root = path.resolve('artifacts/rea-20261021');
fs.mkdirSync(root, { recursive: true });
const env = { ...process.env };
const runtimeFile = `${root}/install/runtime-verified.json`;
if (fs.existsSync(runtimeFile)) {
  const runtime = JSON.parse(fs.readFileSync(runtimeFile, 'utf8'));
  Object.assign(env, { GHIDRA_INSTALL_DIR: runtime.ghidra, JAVA_HOME: runtime.java, REA_ANALYSIS_PROVIDER: 'ghidra', REA_GHIDRA_STARTUP_TIMEOUT_MS: '900000' });
} else {
  // JDK acquisition can finish independently of the large Ghidra archive.
  const jdkRecord = `${root}/install/microsoft-jdk-21.0.12.1-windows-x64.zip.verified.json`;
  const javaHome = `${root}/install/runtime/jdk-21.0.12.1+1`;
  if (fs.existsSync(jdkRecord) && fs.existsSync(`${javaHome}/bin/java.exe`)) {
    const verified = JSON.parse(fs.readFileSync(jdkRecord, 'utf8'));
    if (verified.verified && verified.sha256 === '192441a9d27da813bada974bb88b4cf64d37a9589ed37f204374d411ca5ce07f') env.JAVA_HOME = javaHome;
  }
}
const transport = new StdioClientTransport({
  command: 'C:/Program Files/nodejs/node.exe', args: [`${packageRoot}/scripts/rea.mjs`, 'mcp'],
  env, stderr: 'pipe', maxBufferSize: 32 * 1024 * 1024,
});
transport.stderr?.on('data', value => fs.appendFileSync(`${root}/mcp-stderr.log`, value));
const client = new Client({ name: 'mnemosyne-local-ime-evidence', version: '1.0.0' });
await client.connect(transport);
const inventory = await client.listTools();
fs.writeFileSync(`${root}/mcp-tools.json`, JSON.stringify(inventory, null, 2));
console.log(JSON.stringify({ connected: true, server: client.getServerVersion(), tools: inventory.tools.length }));
if (process.argv.includes('--inventory')) {
  console.log(JSON.stringify(inventory.tools.filter(t => /^(open_binary|close_binary|binary_overview|search_strings|search_procedures|analyze_function|xrefs|decompile|get_pseudocode|binary_session|export_evidence_bundle|read_bytes|list_procedures)$/.test(t.name))));
} else {
  const input = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
  for await (const line of input) {
    if (!line.trim()) continue;
    const request = JSON.parse(line);
    if (request.exit) break;
    if (request.schemas) {
      console.log(JSON.stringify(inventory.tools.filter(t => request.schemas.includes(t.name))));
      continue;
    }
    const started = Date.now();
    console.log(JSON.stringify({ started: request.name, arguments: request.arguments }));
    try {
      const result = await client.callTool({ name: request.name, arguments: request.arguments || {} }, { timeout: 960000 });
      const file = path.join(root, request.output);
      if (!file.startsWith(root + path.sep)) throw new Error('Evidence output escapes investigation directory');
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, JSON.stringify(result, null, 2));
      const structured = result.structuredContent;
      console.log(JSON.stringify({ completed: request.name, output: request.output, elapsed_ms: Date.now() - started, isError: result.isError || false, keys: structured ? Object.keys(structured) : [], preview: JSON.stringify(structured || result.content).slice(0, request.preview || 1400) }));
    } catch (error) {
      fs.appendFileSync(`${root}/mcp-errors.log`, JSON.stringify({ request, error: String(error) }) + '\n');
      console.log(JSON.stringify({ failed: request.name, error: String(error), elapsed_ms: Date.now() - started }));
    }
  }
}
await client.close();
