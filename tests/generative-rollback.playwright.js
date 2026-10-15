async (page) => {
  await page.emulateMedia({reducedMotion:'no-preference'});
  const results=[];
  for(const style of [4,9,10,11])for(const dark of [false,true]){
    const samples=[];
    for(const file of ['original-generative-reference.html','cand_web.html']){
      await page.goto('http://127.0.0.1:8766/'+file);
      await page.setViewportSize({width:1400,height:600});
      await page.evaluate(({style,dark})=>window.updateState({items:['输入法','输入','输入方式','输入体验','输入框'],cur:1,style,dark,fontSize:16,comp:'shurufa',page:1,pages:3}),{style,dark});
      const motion=await page.evaluate(()=>[...document.querySelectorAll('.spin,.dc,#hl')].map(n=>({animation:getComputedStyle(n).animationName,duration:getComputedStyle(n).animationDuration})));
      await page.addStyleTag({content:'*,*::before,*::after{animation:none!important;transition:none!important}'});
      samples.push(await page.evaluate(()=>{
        const out={};
        for(const sel of ['#stage','#cand-box','#cand-list','.cand-item','.cand-text','.cand-idx','#cand-pager','#hl']){
          const n=document.querySelector(sel),c=getComputedStyle(n),r=n.getBoundingClientRect();
          out[sel]={x:r.x,y:r.y,width:r.width,height:r.height,padding:c.padding,fontSize:c.fontSize,color:c.color,background:c.background,opacity:c.opacity,transform:c.transform,tag:n.tagName};
          if(sel!=='#stage')out[sel].text=n.textContent;
        }
        return out;
      }));
      samples.at(-1).motion=motion;
      if(file==='cand_web.html')await page.screenshot({path:`C:/Users/24122/Desktop/输入法/artifacts/restored-${style}-${dark?'dark':'light'}.png`,clip:{x:0,y:0,width:Math.ceil(samples[1]['#stage'].width),height:Math.ceil(samples[1]['#stage'].height)}});
    }
    const differences=[];
    for(const selector of Object.keys(samples[0]))if(JSON.stringify(samples[0][selector])!==JSON.stringify(samples[1][selector]))differences.push(selector);
    results.push({style,dark,passed:differences.length===0,differences});
  }
  await page.goto('http://127.0.0.1:8766/design-workbench.html');
  return {passed:results.filter(r=>r.passed).length,total:results.length,results};
}
