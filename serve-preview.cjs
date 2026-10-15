// Run: node serve-preview.cjs. Local-only serving for the design workbench.
const http=require('http'),fs=require('fs'),path=require('path');
const root=__dirname;
http.createServer((req,res)=>{
 let pathname;try{pathname=decodeURIComponent(new URL(req.url,'http://localhost').pathname);}catch{res.writeHead(400);return res.end();}
 if(pathname==='/')pathname='/design-workbench.html';
 const target=path.resolve(root,'.'+pathname);
 if(!target.startsWith(root+path.sep)){res.writeHead(403);return res.end();}
 fs.readFile(target,(error,body)=>{
  if(error){res.writeHead(404);return res.end('Not found');}
  const types={'.html':'text/html; charset=utf-8','.js':'text/javascript; charset=utf-8','.css':'text/css; charset=utf-8','.json':'application/json; charset=utf-8','.png':'image/png','.md':'text/plain; charset=utf-8'};
  res.setHeader('Content-Type',types[path.extname(target)]||'application/octet-stream');res.end(body);
 });
}).listen(8766,'127.0.0.1',()=>console.log('MMfree preview: http://127.0.0.1:8766/design-workbench.html'));
