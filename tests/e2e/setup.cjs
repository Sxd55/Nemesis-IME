const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto'),{execFileSync}=require('node:child_process');const root=path.resolve(__dirname,'../..');
const files=['cand_web.html','candidate-runtime.js','ui-polish.css','original-generative-runtime.js'];
const hashes=()=>Object.fromEntries(files.map(f=>[f,crypto.createHash('sha256').update(fs.readFileSync(path.join(root,f))).digest('hex')]));
module.exports=async()=>{const before=hashes();fs.mkdirSync(path.join(root,'artifacts/playwright'),{recursive:true});fs.writeFileSync(path.join(root,'artifacts/playwright/production-before.json'),JSON.stringify(before,null,2));
for(const script of ['proposals/ui-lab/build.cjs','proposals/four-d/build.cjs'])execFileSync(process.execPath,[script],{cwd:root,stdio:'inherit'});
return async()=>{const after=hashes();fs.writeFileSync(path.join(root,'artifacts/playwright/production-after.json'),JSON.stringify(after,null,2));if(JSON.stringify(before)!==JSON.stringify(after))throw Error('Production UI sources changed during test execution');};};
