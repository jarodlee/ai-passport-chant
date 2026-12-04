// Execute the shipped portal script, including hostile SSIDs and password-focus behavior.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(require('node:path').join(__dirname,'../main/chant_network.c'),'utf8');
const block=source.match(/static const char portal\[\] =\n([\s\S]*?);\nstatic esp_err_t send_notice/)[1];
const html=[...block.matchAll(/^"(.*)";?$/gm)].map(m=>JSON.parse('"'+m[1]+'"')).join('');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
async function run(selected){
 const input={value:''},password={value:'test-only-pass',focus(){this.focused=true;}},result={textContent:''},button={disabled:false};
 const calls=[];const form={querySelector:()=>button};
 const sandbox={f:form,s:input,p:password,r:result,document:{getElementById:id=>({s:input,p:password}[id])},fetch:async(url,args)=>{
  calls.push({url,args});return {ok:true,json:async()=>({ssid:selected}),text:async()=> '已提交'};
 }};
 vm.runInNewContext(script,sandbox);await new Promise(setImmediate);
 assert.equal(input.value,selected);assert.equal(!!password.focused,!!selected);
 const sending=form.onsubmit({preventDefault(){}});
 assert.equal(result.textContent,'正在提交…');await sending;
 const posted=JSON.parse(calls.find(x=>x.url==='/configure').args.body);
 assert.deepEqual(posted,{ssid:selected,password:'test-only-pass'});
 assert.equal(result.textContent,'已提交');assert.equal(button.disabled,false);
}
(async()=>{await run('Office " & </script> 测试');await run('');console.log('Portal SSID prefill, safe DOM assignment, password focus and submission: PASS');})().catch(e=>{console.error(e);process.exitCode=1;});
