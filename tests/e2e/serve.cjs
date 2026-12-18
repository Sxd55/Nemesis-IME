// Dedicated loopback server. Never reuses or modifies the user's review server on 8766.
const http=require('node:http'),fs=require('node:fs'),path=require('node:path');const root=path.resolve(__dirname,'../..'),port=Number(process.env.IME_TEST_PORT||8877);
const types={'.html':'text/html; charset=utf-8','.js':'text/javascript; charset=utf-8','.css':'text/css; charset=utf-8','.json':'application/json; charset=utf-8','.png':'image/png','.md':'text/plain; charset=utf-8'};
http.createServer((req,res)=>{let url;try{url=decodeURIComponent(new URL(req.url,'http://127.0.0.1').pathname)}catch{res.writeHead(400);return res.end()}
if(url==='/__ime_test_health'){res.setHeader('Content-Type','application/json');return res.end('{"service":"ime-playwright"}')}
const file=path.resolve(root,'.'+url);if(!file.startsWith(root+path.sep)){res.writeHead(403);return res.end()}
fs.readFile(file,(error,data)=>{if(error){res.writeHead(404);return res.end('Not found')}res.setHeader('Content-Type',types[path.extname(file)]||'application/octet-stream');res.setHeader('Cache-Control','no-store');res.end(data)})
}).listen(port,'127.0.0.1',()=>console.log(`IME test server: http://127.0.0.1:${port}`));
