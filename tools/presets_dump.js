const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');
const performance={now:()=>0};
console.log(JSON.stringify(new Function('performance',src+';return PRESETS;')(performance)));
