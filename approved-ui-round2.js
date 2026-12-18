// 2026-12-17 第二轮定案：剪贴板面板竖排角标 + 中英混输英文等宽字体装饰。
// 由 approved-renderer.js 在 place()/syncGeometry()/size() 测量前同步调用，确保所有 12 套预设在竖排与悬停切换下选框与布局完全一致。
(()=>{'use strict';
const card=document.querySelector('.ime-card');if(!card)return;
let clipboard=false,clipboardEmpty=false;

function escapeHtml(s){return s.replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]))}
function syncRound2DOM(isClip,isEmpty){
  if(typeof isClip==='boolean')clipboard=isClip;
  if(typeof isEmpty==='boolean')clipboardEmpty=isEmpty;
  card.classList.toggle('clip-panel',clipboard);
  card.classList.toggle('clip-empty',clipboard&&clipboardEmpty);
  let badge=card.querySelector('.clip-badge');
  if(clipboard){
    if(!badge){badge=document.createElement('span');badge.className='clip-badge';badge.textContent='剪贴板';}
    const list=card.querySelector('.cand-list');
    if(list&&badge.nextSibling!==list)list.before(badge);
  }else if(badge){badge.remove();}
  if(!clipboard){
    for(const node of card.querySelectorAll('.cand-text,.cand-word')){
      const text=node.textContent||'';
      if(node.dataset.latinText===text)continue;
      const hasLatin=/[A-Za-z]/.test(text);
      const isMixed=hasLatin&&(/[\u4e00-\u9fff]/.test(text)||(/[A-Z]/.test(text)&&/[a-z]/.test(text)));
      if(isMixed){
        node.innerHTML=escapeHtml(text).replace(/[A-Za-z][A-Za-z0-9._-]*/g,m=>'<span class="latin">'+m+'</span>');
        node.dataset.latinText=text;
      }else if(node.dataset.latinText){
        delete node.dataset.latinText;
      }
    }
  }
}

window.syncIMERound2DOM=syncRound2DOM;
window.getIMERound2State=()=>({clipboard,clipboardEmpty,hasBadge:!!card.querySelector('.clip-badge'),darkText:card.classList.contains('glass-dark-text')});
const cur=window.getIMEState?.();
syncRound2DOM(!!cur?.clipboard,!!cur?.clipboardEmpty);
})();
