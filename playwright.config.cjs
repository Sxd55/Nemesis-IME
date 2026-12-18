const {defineConfig}=require('@playwright/test');
const port=Number(process.env.IME_TEST_PORT||8877);
if(!Number.isInteger(port)||port<1024||port>65535)throw Error('IME_TEST_PORT must be an integer between 1024 and 65535');
const baseURL=`http://127.0.0.1:${port}/`;
module.exports=defineConfig({
  testDir:'./tests/e2e',testMatch:'**/*.spec.cjs',fullyParallel:false,workers:1,
  forbidOnly:!!process.env.CI,retries:0,timeout:120000,globalTimeout:300000,
  globalSetup:require.resolve('./tests/e2e/setup.cjs'),
  outputDir:'artifacts/playwright/results',
  reporter:[['list'],['html',{outputFolder:'artifacts/playwright/report',open:'never'}],['json',{outputFile:'artifacts/playwright/results.json'}],['junit',{outputFile:'artifacts/playwright/junit.xml'}]],
  use:{baseURL,viewport:{width:1440,height:1050},screenshot:'only-on-failure',
    channel:process.env.PW_BROWSER_CHANNEL||(process.platform==='win32'?'msedge':undefined),
    launchOptions:{...(process.env.PW_EXECUTABLE_PATH?{executablePath:process.env.PW_EXECUTABLE_PATH}:{}),args:['--enable-unsafe-swiftshader']}
  },
  webServer:{command:'node tests/e2e/serve.cjs',url:baseURL+'__ime_test_health',timeout:20000,reuseExistingServer:false,env:{IME_TEST_PORT:String(port)},stdout:'pipe',stderr:'pipe'}
});
