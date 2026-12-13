const facilities = [
    {id:'RF-01', name:'Aster Freight Exchange', short:'Aster Exchange', zh:'阿斯特货运枢纽', type:'Distribution', region:1, longitude:-29.0, latitude:16.5},
    {id:'RF-02', name:'Kestrel Logistics Hub', short:'Kestrel Hub', zh:'隼翼物流枢纽', type:'Distribution', region:1, longitude:-46.8, latitude:28.2},
    {id:'R01-D1-S001', name:'Aster Claim 01', short:'Aster Claim 01', zh:'阿斯特矿区 01', type:'Extraction', region:1, longitude:1.9, latitude:27.5},
    {id:'R01-D1-M001', name:'Aster Foundry', short:'Aster Foundry', zh:'阿斯特铸造厂', type:'Processing', region:1, longitude:16, latitude:8},
    {id:'R01-D2-S012', name:'Kestrel Quarry', short:'Kestrel Quarry', zh:'隼翼采石场', type:'Extraction', region:1, longitude:-7, latitude:4.7},
    {id:'R01-D2-M008', name:'Meridian Works', short:'Meridian Works', zh:'子午工业园', type:'Processing', region:1, longitude:13, latitude:42},
    {id:'RF-03', name:'Boreal Transfer Depot', short:'Boreal Depot', zh:'北境转运站', type:'Transfer', region:1, longitude:-1, latitude:49},
    {id:'MD-01', name:'Northbank Medical', short:'Northbank Medical', zh:'北岸医疗站', type:'Medical', region:1, longitude:27, latitude:33},
    {id:'R02-D1-M004', name:'Cinder Refinery', short:'Cinder Refinery', zh:'余烬精炼厂', type:'Processing', region:2, longitude:48, latitude:8},
    {id:'RF-05', name:'Vesper Freight Hub', short:'Vesper Hub', zh:'暮星货运枢纽', type:'Distribution', region:2, longitude:61, latitude:30},
    {id:'R02-D1-S004', name:'Vesper Pit 04', short:'Vesper Pit 04', zh:'暮星矿坑 04', type:'Extraction', region:2, longitude:76, latitude:14},
    {id:'RST-09', name:'Oxbow Survey Station', short:'Oxbow Survey', zh:'曲湾观测站', type:'Research', region:1, longitude:-25.5, latitude:6.7},
].map(node => ({ ...node, planet:'Meridian' }));
const cargo = [
    ['MEC02','Industrial Tools','工业工具','Mechanical',2,30,.19,26000],
    ['FOO04','Refrigerated Produce','冷藏农产品','Food',3,21,.14,22000],
    ['IND01','Iron Ore','铁矿石','Industrial materials',1,40,.11,3000],
    ['POS01','Dispatch Pouches','调度邮袋','Postal',1,2,.014,2000],
    ['MED01','Medical Supplies','医疗物资','Medical',4,8,.066,125000],
    ['ELE02','Circuit Assemblies','电路组件','Electronics',4,10,.11,210000],
    ['ENE01','Industrial Lubricant','工业润滑油','Energy',2,16,.22,48000],
    ['CON01','Textile Bales','纺织捆包','Consumer goods',1,23,.32,11000],
    ['SCI04','Sealed Core Samples','密封岩芯样本','Scientific',5,4,.02,525000],
    ['INF01','Structural Couplers','结构连接件','Infrastructure',3,53,.28,65000],
];
const catalog = [
    [0,2,0,'Standard',2,447,9.2,33793,12020,2,'compatible',63],
    [0,7,1,'Scheduled',3,816,18,68400,25100,3,'incompatible',71],
    [1,3,2,'Economy',12,967,30,46200,18750,2,'compatible',79],
    [0,6,3,'Express',4,638,12,27150,9925,3,'compatible',91],
    [6,7,4,'Critical',3,646,15,104500,42230,5,'warning',105],
    [0,5,5,'Priority',5,885,20,84350,34900,4,'compatible',119],
    [3,0,6,'Dedicated',4,670,16,59750,23100,3,'compatible',142],
    [1,4,7,'Economy',3,694,14,31600,10400,1,'compatible',156],
    [5,11,8,'Express',2,827,19,129900,44750,5,'incompatible',169],
    [0,3,9,'Standard',4,714,17,65820,23000,3,'compatible',193],
    [9,8,2,'Economy',10,593,16,48600,23300,2,'compatible',225],
    [8,10,9,'Dedicated',8,756,24,77100,29500,4,'compatible',247],
    [4,1,7,'Standard',2,694,15,40200,14500,2,'warning',262],
    [0,4,0,'Priority',3,614,17,62400,21100,3,'compatible',285],
    [2,0,0,'Standard',4,447,11,50200,16500,2,'compatible',311],
    [11,3,9,'Express',3,652,16,71400,23000,3,'warning',339],
];
const patterns = {
    regional: () => true, bulk: x => x.massKg >= 200, valuable: x => x.declaredCents > 300000,
    cold: x => x.equipment.includes('Refrigeration'), emergency: x => ['Express','Critical'].includes(x.service),
    empty: () => false, compatibility: x => x.eligibility !== 'compatible',
    revision: () => true, expiry: () => true, npc: () => true,
};
export const scenarios = ['regional','bulk','valuable','cold','emergency','compatibility','empty','revision','expiry','npc','100','1000'];
export const fixtureTime = 31440;

export function makeFixture(scenario = 'regional') {
    const size = scenario === '100' || scenario === '1000' ? Number(scenario) : catalog.length;
    const all = Array.from({length:size}, (_,i) => {
        const [from,to,commodity,service,quantity,distanceKm,durationMinutes,rewardCents,costCents,difficulty,eligibility,expires] = catalog[i%catalog.length];
        const [cargoId,cargoName,cargoZh,category,tier,unitMass,unitVolume,unitDeclared] = cargo[commodity];
        const origin = facilities[from], destination = facilities[to];
        const massKg = unitMass*quantity;
        const blocking = commodity === 1 ? ['equipment/Refrigeration'] : commodity === 8 ? ['license/ControlledFreight'] : [];
        const warnings = eligibility === 'warning' ? ['shortWindow'] : [];
        const ref = i ? `FR-${String(1028+i).padStart(4,'0')}` : 'SP-0001';
        const delivery = 1.65 * durationMinutes * 60;
        return {id:i ? `FMR/${1028+i}` : 'SP-0001', displayCode:ref, cargoId, cargoName, cargoZh, category, tier, service,
            quantity, massKg, volumeM3:unitVolume*quantity, declaredCents:unitDeclared*quantity,
            size: massKg<=5?'XS':massKg<=25?'S':massKg<=100?'M':massKg<=500?'L':'XL',
            origin:origin.id, destination:destination.id, client:destination.name,
            pickup:origin.id+'/PICKUP/01', delivery:destination.id+'/DELIVERY/01',
            distanceKm, durationMinutes, pickupDistanceKm:from===0?0:Math.round(Math.hypot(origin.latitude-16.5,origin.longitude+29)*24),
            rewardCents, costCents, netCents:rewardCents-costCents, pickupCents: from===0?0:1400,
            transportCents: Math.round(costCents*.69), handlingCents: Math.round(costCents*.24), insuranceCents: Math.round(costCents*.07),
            riskCents: eligibility==='warning'?1650:0, playerCostCents:costCents+(from===0?0:1400)+(eligibility==='warning'?1650:0),
            difficulty, difficultyFactors:[.48,.3,.2,.17,.1].map((x,j)=>Math.min(.96,x+(difficulty-2)*.12+(i%3)*j*.025)),
            marketReason:commodity===0?'Stock fell below the industrial tools target at this facility.':commodity===1?'Fresh produce is due at the next cold-chain delivery window.':'The destination has an outstanding inventory replenishment request.',
            marketReasonZh:commodity===0?'该设施的工业工具库存低于目标。':commodity===1?'下一轮冷链交付需要补充新鲜农产品。':'目的设施有待处理的库存补给需求。',
            eligibility, blocking, warnings, modes:['SurfaceQuantumFlight','SurfaceManualFlight'],
            equipment:commodity===1?['Refrigeration']:[], licenses:commodity===8?['ControlledFreight']:[],
            tags:commodity===1?['Cold chain']:commodity===8?['Controlled']:commodity===5?['Fragile']:[],
            marketCategories:[commodity===3?'Courier Services':'Regional Freight'],
            contractVersion:1, quoteVersion:2, status:'available', createdAt:fixtureTime-1830,
            expiresAt:fixtureTime+expires*60+(i>=16?i*3:0), deliveryAllowanceSeconds:delivery,
            deliveryWindowStartsAfterSeconds:commodity===1?delivery*.6:null,
            returnLoad:to===0, returnOrigin:to===0?origin.id:null};
    });
    const check = patterns[scenario] ?? (()=>true);
    return { schemaVersion:1, revision:48, eventSequence:0, worldTime:fixtureTime, currentFacility:'RF-01', facilities,
        offers:all.filter(check), events:[], vehicle:{name:'Survey Vessel', balanceCents:1248060, maxMassKg:750,
            availableMassKg:430,maxVolumeM3:4,availableVolumeM3:3.2,
            modes:['SurfaceQuantumFlight','SurfaceManualFlight'],equipment:['Cargo lashing'],licenses:['Surface freight']},
        player:{longitude:-40.1,latitude:14.5}, caption:'fixtureGeography' };
}
