// Rasterize only the exact user-approved SVG geometry and palette; no network.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { chromium } = require('@playwright/test');
const root = path.resolve(__dirname, '..');
const source = path.join(root, 'proposals/mnemosyne-review/round-4/assets');
const output = path.join(root, 'assets/brand');
const sizes = [16,20,24,32,40,48,64,128,256];
const digest = b => crypto.createHash('sha256').update(b).digest('hex');
function ico(images) {
  const header=Buffer.alloc(6+16*images.length); header.writeUInt16LE(1,2); header.writeUInt16LE(images.length,4);
  let offset=header.length;
  images.forEach(({size,data},i)=>{
    const at=6+i*16;header[at]=header[at+1]=size===256?0:size;
    header.writeUInt16LE(1,at+4);header.writeUInt16LE(32,at+6);
    header.writeUInt32LE(data.length,at+8);header.writeUInt32LE(offset,at+12);offset+=data.length;
  });
  return Buffer.concat([header,...images.map(x=>x.data)]);
}
(async()=>{
  fs.mkdirSync(output,{recursive:true});
  const reference=fs.readFileSync(path.join(source,'chorus-violet-dark.svg'),'utf8').match(/<path\b[^>]*>/g);
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined,headless:true});
  const page=await browser.newPage({deviceScaleFactor:1});
  const results=[];
  try {
    for(const [variant,name] of [['app','mnemosyne'],['light','mnemosyne-light'],['dark','mnemosyne-dark']]){
      const original=fs.readFileSync(path.join(source,`chorus-violet-${variant}.svg`),'utf8');
      if(JSON.stringify(original.match(/<path\b[^>]*>/g))!==JSON.stringify(reference))throw Error('Unapproved geometry change');
      const svg=original.replace(/<title>[\s\S]*?<\/title>/,'<title>Mnemosyne · 九音 · 泉影</title>');
      fs.writeFileSync(path.join(output,`${name}.svg`),svg+'\n');
      const images=[];
      for(const size of sizes){
        await page.setViewportSize({width:size,height:size});
        await page.setContent(`<html><style>html,body{margin:0;width:100%;height:100%;background:transparent}svg{display:block;width:100%;height:100%}</style><body>${svg}</body></html>`);
        const data=await page.screenshot({omitBackground:true,animations:'disabled'});
        fs.writeFileSync(path.join(output,`${name}-${size}.png`),data);images.push({size,data});
      }
      const data=ico(images);fs.writeFileSync(path.join(output,`${name}.ico`),data);
      results.push({variant,file:`${name}.ico`,sizes,sha256:digest(data),source_sha256:digest(original),geometry_matches_approved:true});
    }
  } finally {await browser.close();}
  const png=fs.readFileSync(path.join(output,'mnemosyne-light-256.png'));
  const lines=['// Generated from approved chorus-violet-light.svg by tools/build-brand-icons.cjs.', '#pragma once','#include <cstddef>','namespace mnbrand { inline constexpr unsigned char kHeaderPng[] = {'];
  for(let i=0;i<png.length;i+=24)lines.push([...png.subarray(i,i+24)].map(x=>'0x'+x.toString(16).padStart(2,'0')).join(',')+',');
  lines.push('}; }');fs.writeFileSync(path.join(root,'approved-brand-png.h'),lines.join('\n')+'\n');
  fs.writeFileSync(path.join(output,'manifest.json'),JSON.stringify({approval:'proposals/mnemosyne-review/round-4/review-export-20261021.json',selected:'chorus-violet',external_requests:[],icons:results},null,2)+'\n');
  console.log('Built 3 approved icon groups, 9 exact-resolution PNGs each, and native header asset.');
})().catch(e=>{console.error(e);process.exitCode=1;});
