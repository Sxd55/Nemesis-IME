const path=require('node:path');
const base=require('../playwright.config.cjs');
const url='http://127.0.0.1:8891/';
module.exports={...base,
  testDir:path.resolve(__dirname,'e2e'),globalSetup:undefined,
  outputDir:path.resolve(__dirname,'../artifacts/experience-20261021/browser-results'),
  reporter:[['line'],['json',{outputFile:path.resolve(__dirname,'../artifacts/experience-20261021/browser-results.json')}]],
  use:{...base.use,baseURL:url},
  webServer:{...base.webServer,cwd:path.resolve(__dirname,'..'),url:url+'__ime_test_health',env:{IME_TEST_PORT:'8891'}}
};
