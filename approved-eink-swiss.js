// 28 电子墨水屏：翻页时整屏刷新闪一次（模拟墨水屏残影刷新）。只在页码变化时触发，选词不闪。
(()=>{'use strict';
const card=document.querySelector('.ime-card');if(!card)return;
let lastPage=null,lastLook=null;
function check(){
  const s=window.getIMEState?.();if(!s)return;
  const look=card.dataset.look;
  if(look==='eink'&&lastLook==='eink'&&lastPage!==null&&s.page!==lastPage&&s.motion!==false){
    card.classList.remove('eink-refresh');void card.offsetWidth;card.classList.add('eink-refresh');
  }
  lastPage=s.page;lastLook=look;
}
card.addEventListener('animationend',e=>{if(e.animationName==='ime-eink-flash')card.classList.remove('eink-refresh')});
for(const key of ['updateIME','updateState']){
  const original=window[key];if(typeof original!=='function')continue;
  window[key]=function(...args){const result=original.apply(this,args);requestAnimationFrame(()=>requestAnimationFrame(()=>{try{check()}catch{}}));return result};
}
check();
})();
