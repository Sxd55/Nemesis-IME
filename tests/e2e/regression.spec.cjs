const {test,expect}=require('@playwright/test');
const fs=require('node:fs/promises'),path=require('node:path'),vm=require('node:vm'),{pathToFileURL}=require('node:url');
const root=path.resolve(__dirname,'../..');
const suites=[['四模块单文件：35 项检查','proposals/four-d/verify.playwright.js',35],['实时 WebGL：32 项检查','proposals/ui-lab/verify-round-6.playwright.js',32]];
for(const [name,relative,expectedCount]of suites)test(name,async({page,browser,baseURL},testInfo)=>{
  const outputDir=testInfo.outputPath('screenshots');await fs.mkdir(outputDir,{recursive:true});
  const contexts=[],traces=[];let failed=true;
  // All legacy suite contexts are fresh and traced. No persistent user browser profile or storage state.
  const isolatedBrowser={newContext:async options=>{const context=await browser.newContext(options);await context.tracing.start({screenshots:true,snapshots:true,sources:true});const record={context,closed:false,index:contexts.length};contexts.push(record);
    const close=async()=>{if(record.closed)return;record.closed=true;const file=testInfo.outputPath(`context-${record.index}.zip`);await context.tracing.stop({path:file});traces.push(file);await context.close()};record.close=close;
    return new Proxy(context,{get(target,key){if(key==='close')return close;const value=Reflect.get(target,key);return typeof value==='function'?value.bind(target):value}})
  }};
  try{const file=path.join(root,relative),source=await fs.readFile(file,'utf8');const run=new vm.Script('('+source+')',{filename:file}).runInThisContext();
    const result=await run(page,{baseURL,outputDir:outputDir.replace(/\\/g,'/')+'/',browser:isolatedBrowser,fileURL:pathToFileURL(path.join(root,'proposals/four-d/cand_web.html')).href});
    await testInfo.attach('named-check-results',{body:Buffer.from(JSON.stringify(result,null,2)),contentType:'application/json'});
    await fs.writeFile(testInfo.outputPath('checks.json'),JSON.stringify(result,null,2));
    expect(result.total,'suite should not silently drop checks').toBe(expectedCount);
    expect(result.failures,JSON.stringify(result.failures,null,2)).toEqual([]);
    expect(result.passed).toBe(expectedCount);failed=false;
  }finally{
    for(const record of contexts)if(!record.closed){if(failed){for(const [index,p]of record.context.pages().entries()){try{await p.screenshot({path:testInfo.outputPath(`failure-${record.index}-${index}.png`),fullPage:true})}catch{}}}await record.close()}
    for(const file of traces){if(failed)await testInfo.attach(path.basename(file),{path:file,contentType:'application/zip'});else await fs.rm(file,{force:true})}
    for(const name of await fs.readdir(outputDir))if(name.endsWith('.png'))await testInfo.attach(name,{path:path.join(outputDir,name),contentType:'image/png'});
  }
});
