// Rebuild the four original generative presets from the pre-edit reference.
const fs=require('fs');
const reference=fs.readFileSync('original-generative-reference.html','utf8');
const apply=reference.match(/  function applyStyleClass\(stIdx\) \{[\s\S]*?(?=\n  \/\/ 高亮块)/)?.[0];
const update=reference.match(/  window\.updateState = function\(state\) \{[\s\S]*?\n  \};/)?.[0];
if(!apply||!update)throw new Error('Original generative runtime not found');
const source='// Original code extracted verbatim from original-generative-reference.html.\nlet lastPage = -1;\nlet originalGenerativeActive = false;\n'+apply+'\n'+update.replace('window.updateState = function(state)','function updateOriginalGenerativeState(state)').replace(/\};\s*$/,'}')+'\n';
fs.writeFileSync('original-generative-runtime.js',source);
