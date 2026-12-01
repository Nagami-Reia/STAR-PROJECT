"""Build the offline WebGL shader reference and fixed phase/composition fixtures."""
import json
import math
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "Source" / "StarProject"
gallery_distance = float(re.search(
    r"GalleryDistanceM\s*=\s*([\d.]+)",
    (NATIVE / "PlanetProxyComponent.h").read_text(encoding="utf-8"),
)[1]) / 1e6
profiles = []
source = (NATIVE / "SurveyAtmosphereModel.cpp").read_text(encoding="utf-8")
for row in (NATIVE / "PlanetProxyProfiles.inl").read_text(encoding="utf-8").splitlines():
    if not row.startswith("PLANET_PROXY("):
        continue
    body, name, *settings = [item.strip() for item in row[13:-1].split(",")]
    x, y, z, *visual = map(float, settings)
    physical = re.search(r'TEXT\("' + name + r'"\),\s*([^}]+)\},\s*([^}]+)\}', source)
    radius, density, mass, temp, cooling, _rotation, *gas = [
        float(entry.strip(" {\n\r")) for entry in physical[1].split(",")
    ]
    aerosol = float(physical[2])
    gravity = 4 * math.pi / 3 * 6.67430e-11 * density * radius * 1000
    temperature = temp - cooling / 3
    molar = sum(a * b for a, b in zip(gas, [.0280134, .0319988, .0440095, .039948]))
    pressure = mass * gravity / (4 * math.pi * (radius * 1000) ** 2)
    scale = 8.314462618 / molar * temperature / gravity / 1000 / radius
    sigma = 1e-31 * sum(a * b for a, b in zip(gas, [5.6, 4.93, 14.1, 4.82]))
    extinction = pressure / (1.380649e-23 * temperature) * sigma * 1000 * radius
    optical = [extinction * (525.07 / wavelength) ** 4 for wavelength in [680, 550, 440]]
    chroma, depth, period, layer_m = visual[11:]
    neutral = sum(a * b for a, b in zip(optical, [.2126, .7152, .0722]))
    optical = [neutral + (value - neutral) * chroma for value in optical]
    layer = layer_m / (radius * 1000)
    profiles.append({
        "id": body, "name": name, "geometry": [x / 1e6, y / 1e6, z / 1e6, radius / 1000],
        "low": visual[:3], "high": visual[3:6], "art": visual[6:10], "style": visual[10],
        "optical": optical + [aerosol / (scale * .12)],
        "atmosphere": [scale, scale * .12, 1 + max(8 * scale, layer * 1.3), .76],
        "weather": [depth, period, visual[10], layer],
    })
assert len(profiles) == 4

shader_folder = ROOT / "Tools" / "SurfaceShaders"
shader = "\n".join((shader_folder / name).read_text(encoding="utf-8")
                   for name in ["PlanetWeather.ush", "PlanetProxy.ush"])
# HLSL permits vector + scalar. GLSL permits the same operators and uses
# different spellings for vector constructors and two built-in functions.
for hlsl, glsl in {"float3": "vec3", "float4": "vec4", "frac": "fract", "lerp": "mix"}.items():
    shader = re.sub(r"\b" + hlsl + r"\b", glsl, shader)

html = r"""<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><title>远星 · 轨道渲染参考</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#090d12;color:#e6eef3;font:14px 'Microsoft YaHei',sans-serif}
main{max-width:1560px;margin:0 auto;padding:26px 44px 20px}
header{display:flex;justify-content:space-between;align-items:end;margin-bottom:16px}
h1{font-size:30px;font-weight:500;letter-spacing:.11em;margin:0}
small,p,figcaption{color:#a7b6c1}p{margin:0}small{font:12px Consolas,monospace}
a{color:#b2c4d4;text-underline-offset:4px}header aside{text-align:right}header aside small{display:block;margin-bottom:5px}
figure{margin:0;position:relative}canvas{display:block;width:100%;height:auto;background:#03060a}
#gallery{border:1px solid #293542}#gallery-labels{position:absolute;inset:0;pointer-events:none}
.tag{position:absolute;transform:translateX(-50%);color:#b7c5cd;font:12px Consolas,monospace;letter-spacing:.15em}
section{display:grid;grid-template-columns:repeat(4,1fr);gap:12px;margin-top:12px}
section canvas{border:1px solid #1c2832}
figcaption{position:absolute;bottom:12px;left:14px;font-size:12px}
footer{margin-top:13px;font-size:12px}#fault{color:#ff9c7d}
#materials{margin-top:32px;padding:20px 0 8px;border-top:1px solid #293542}
#materials h2{font-size:24px;font-weight:500;margin:0 0 6px}
#materials section{margin-top:16px}#materials figcaption{font:12px Consolas,'Microsoft YaHei',sans-serif}
.weather-control{margin:10px 0 1px;display:flex;align-items:center;gap:12px;color:#c4ced3}
.weather-control input[type="range"]{width:min(32vw,350px);accent-color:#a8bbc7}
button{font:inherit;background:#18222c;border:1px solid #485c69;color:#e4edf3;padding:5px 12px;cursor:pointer}
</style><main>
<header><h1>远星 · 行星轨道渲染</h1><aside><small>REND-P1-001 / WEBGL REFERENCE</small><a href="#materials">查看材质细节</a></aside></header>
<figure><canvas id="gallery" width="1472" height="585"></canvas><div id="gallery-labels"></div></figure>
<div class="weather-control">
<button type="button" id="play" aria-pressed="false">播放天气</button>
<label for="weather-time">天气时间</label><input id="weather-time" type="range" min="0" max="21600" step="30" value="0">
<output id="weather-label" for="weather-time">00:00</output>
<label><input type="checkbox" id="show-weather" checked>显示云尘</label>
</div>
<section id="phases">
<figure><canvas width="350" height="171"></canvas><figcaption>满相</figcaption></figure>
<figure><canvas width="350" height="171"></canvas><figcaption>半相</figcaption></figure>
<figure><canvas width="350" height="171"></canvas><figcaption>弯月</figcaption></figure>
<figure><canvas width="350" height="171"></canvas><figcaption>逆光</figcaption></figure>
</section>
<footer><p>固定机位参考 · 共享轨道着色函数 · 相位样例使用 Rime</p><p id="fault"></p></footer>
<article id="materials">
<h2>近轨道材质</h2><p>统一视角、屏幕尺寸和光照</p>
<section>
<figure><canvas width="350" height="282"></canvas><figcaption>MERIDIAN · 岩原与盆地</figcaption></figure>
<figure><canvas width="350" height="282"></canvas><figcaption>FERRUM · 氧化铁与沉积层</figcaption></figure>
<figure><canvas width="350" height="282"></canvas><figcaption>RIME · 冰原与裂隙</figcaption></figure>
<figure><canvas width="350" height="282"></canvas><figcaption>CINDER · 火山灰与硫化带</figcaption></figure>
</section>
</article>
</main><script>
const bodies = __PROFILES__;
const sharedShader = __SHADER__;
const galleryDistance = __GALLERY_DISTANCE__;
const fragment = `#version 300 es
precision highp float;
out vec4 color;
uniform vec2 viewport;
uniform vec4 geometry[4], optics[4], atmos[4], art[4], weather[4];
uniform vec3 low[4], high[4], star;
uniform float style[4];
uniform int count;
uniform bool isGallery;
uniform float cameraDistance;
uniform float weatherTime, weatherWeight;

${sharedShader}

// Approximate the existing Meridian macro relief in this shader-only reference.
// UE samples the original triangle surface directly for its proxy.
vec3 meridianReference(vec3 n, vec3 lo, vec3 hi)
{
    float hills = 790. * sin(5. * n.y + 3. * n.z) * cos(4. * n.x - 2. * n.z)
        + 230. * sin(13. * n.z + 7. * n.x) * cos(9. * n.y);
    vec3 d = (n - vec3(.94,.32,.085)) / vec3(.4472,.13,.24);
    float ridge = 5100. * exp(-dot(d,d));
    float b = distance(n, normalize(vec3(.89,.42,-.17)));
    float basin = -1850. * exp(-pow(b/.16,2.)) + 680. * exp(-pow(abs(b-.19)/.055,2.));
    float h = .55 * smoothstep(.045,.15,distance(n,vec3(1,0,0))) * (hills + ridge + basin);
    float rock = proxyNoise(n * 28.) * .085 + .9575;
    return mix(lo, hi, smoothstep(-92.,135.,h)) * rock;
}
vec2 hit(vec3 eye, vec3 ray, float radius)
{
    float t = -dot(eye,ray);
    float delta = radius*radius - dot(eye,eye) + t*t;
    if (delta <= 0.) return vec2(-1.);
    return t + vec2(-1.,1.)*sqrt(delta);
}
void main()
{
    vec2 screen = (2.*gl_FragCoord.xy - viewport) / viewport.y;
    vec3 ray = normalize(vec3(screen.x * .235 + (isGallery ? .055 : 0.),
                              -1., screen.y * .235 + (isGallery ? .020 : 0.)));
    float rayFootprint = max(length(dFdx(ray)), length(dFdy(ray)));
    vec3 camera = vec3(0.,cameraDistance,0.);
    vec3 rgb = vec3(.0010,.0017,.0028);
    float stellar = proxyHash(vec3(floor(gl_FragCoord.xy*.43),4.3));
    if (stellar > .998) rgb += vec3(.022,.027,.038) * (stellar - .997) * 280.;
    float nearest = 1.e10;
    for (int i=0; i<4; ++i)
    {
        if (i >= count) break;
        vec3 eye = (camera - geometry[i].xyz) / geometry[i].w;
        vec2 surface = hit(eye, ray, 1.);
        if (surface.x > 0. && surface.x * geometry[i].w < nearest)
            nearest = surface.x * geometry[i].w;
    }
    if (nearest < 1.e9) rgb = vec3(0.);
    for (int i=0; i<4; ++i)
    {
        if (i >= count) break;
        vec3 eye = (camera - geometry[i].xyz) / geometry[i].w;
        vec3 sun = normalize(isGallery ? star - geometry[i].xyz : star);
        vec2 shell = hit(eye, ray, atmos[i].z);
        float stop = min(shell.y, nearest / geometry[i].w);
        vec4 w = weather[i];
        w.x *= weatherWeight;
        if (shell.x > 0. && stop > shell.x)
        {
            vec3 origin = eye + ray * shell.x;
            rgb += proxyScatter(origin, ray, stop-shell.x, sun, optics[i], atmos[i]) * art[i].z
                + weatherAtLimb(origin, ray, stop-shell.x, sun, w, weatherTime);
        }
        vec2 surface = hit(eye, ray, 1.);
        if (surface.x <= 0. || abs(surface.x * geometry[i].w - nearest) > .0001) continue;
        vec3 n = normalize(eye + ray * surface.x);
        float detail = 1. - smoothstep(.008, .030, rayFootprint * length(eye) / max(.35,dot(n,-ray)));
        vec3 a = proxyAlbedo(n, meridianReference(n,low[i],high[i]), low[i],high[i],style[i],art[i].y,detail);
        vec3 ground = proxySurface(n,-ray,sun,a,optics[i],atmos[i],art[i]);
        rgb += weatherOverSurface(ground,n,-ray,sun,w,weatherTime);
    }
    color = vec4(pow(1. - exp(-rgb * 1.32),vec3(.454545)),1.);
}`;
const vertex = `#version 300 es
void main(){ vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
gl_Position = vec4(p * 2. - 1.,0.,1.); }`;

function draw(canvas, records, light, gallery){
    const gl = canvas.getContext("webgl2", {preserveDrawingBuffer:true, antialias:false});
    if (!gl) throw Error("WebGL2 unavailable");
    function compile(type, source) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader,source); gl.compileShader(shader);
        if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
        return shader;
    }
    const program = gl.createProgram();
    gl.attachShader(program,compile(gl.VERTEX_SHADER,vertex));
    gl.attachShader(program,compile(gl.FRAGMENT_SHADER,fragment));
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    const loc = name => gl.getUniformLocation(program,name);
    const values = key => records.flatMap(record => record[key]);
    for(const [uniform,key] of [["geometry","geometry"],["optics","optical"],["atmos","atmosphere"],["art","art"]])
        gl.uniform4fv(loc(uniform+"[0]"),values(key));
    gl.uniform4fv(loc("weather[0]"),values("weather"));
    for (const key of ["low","high"]) gl.uniform3fv(loc(key+"[0]"),values(key));
    gl.uniform1fv(loc("style[0]"),values("style"));
    gl.uniform3fv(loc("star"),light);
    gl.uniform1i(loc("count"),records.length);
    gl.uniform1i(loc("isGallery"),Number(gallery));
    gl.uniform1f(loc("cameraDistance"),gallery ? galleryDistance : 42);
    gl.uniform2f(loc("viewport"),canvas.width,canvas.height);
    gl.viewport(0,0,canvas.width,canvas.height);
    const render = (seconds=0, weight=1) => {
        gl.uniform1f(loc("weatherTime"),seconds);
        gl.uniform1f(loc("weatherWeight"),weight);
        gl.drawArrays(gl.TRIANGLES,0,3);
    };
    render();
    if (gl.getError() !== gl.NO_ERROR) throw Error("WebGL draw failed");
    const pixel = (x,y,channels=false) => {
        const p = new Uint8Array(4);
        gl.readPixels(x,y,1,1,gl.RGBA,gl.UNSIGNED_BYTE,p);
        return channels ? [...p.slice(0,3)] : p[0]+p[1]+p[2];
    };
    return {pixel, render};
}

try {
    const gallery = document.querySelector("#gallery");
    const galleryDraw = draw(gallery,bodies,[13.92,17.28,-9.12],true);
    const galleryPixel = galleryDraw.pixel;
    const labels = document.querySelector("#gallery-labels");
    const globeCenters = bodies.map(body => {
        const [x,y,z,r] = body.geometry, d = galleryDistance-y;
        const width = gallery.width, height = gallery.height;
        const px = .5 + ((x/d-.055)/.235) * height / width * .5;
        const py = .5 - ((z/d-.020)/.235) * .5;
        const label = document.createElement("span");
        label.className = "tag"; label.textContent = body.name.toUpperCase();
        label.style.left = (100*px)+"%";
        label.style.top = Math.min(96,100*(py + r/d/.235*.5)+3.1)+"%";
        labels.append(label);
        return galleryPixel(Math.round(px*width), Math.round((1-py)*height));
    });
    const panels = [...document.querySelectorAll("#phases canvas")];
    const lights = [[-.22,1,.3],[-1,0,.16],[-.72,-.68,.14],[0,-1,0]];
    const rime = {...bodies[2], geometry:[0,0,0,7.3]};
    const phase = panels.map((canvas,i) => {
        const {pixel} = draw(canvas,[rime],lights[i],false);
        const x=canvas.width/2,y=Math.floor(canvas.height/2);
        const offset = i === 2 ? 57 : 48;
        return {center:pixel(x,y), left:pixel(x-offset,y), right:pixel(x+offset,y)};
    });
    const fixture = document.createElement("canvas");
    fixture.width = 350; fixture.height = 171;
    const solid = (geometry, albedo) => ({
        ...rime, geometry, style:0, low:albedo, high:albedo, optical:[0,0,0,0], weather:[0,0,0,0],
    });
    const far = solid([0,0,0,7.3],[.02,.06,.55]);
    const near = solid([0,10,0,4.1],[.55,.06,.02]);
    const depthPixel = draw(fixture,[near,far],[0,1,0],false).pixel;
    const depth = {overlap:depthPixel(175,85,true), exposedFar:depthPixel(232,85,true)};
    const reverse = draw(fixture,[far,near],[0,1,0],false).pixel(175,85,true);
    const depthPass = depth.overlap[0] > depth.overlap[2] + 80
        && depth.exposedFar[2] > depth.exposedFar[0] + 80
        && depth.overlap.every((channel,i) => channel === reverse[i]);
    const materialDraws = [...document.querySelectorAll("#materials canvas")].map((canvas,i) => {
        const subject = {...bodies[i], geometry:[0,0,0,7.3]};
        return draw(canvas,[subject],[-.48,1,.28],false);
    });
    const materials = materialDraws.map(item => item.pixel(175,141,true));
    const weatherDelta = materialDraws.map(item => {
        const sample = () => [96,135,174,213,252].flatMap(x => [94,124,154,184].map(y => item.pixel(x,y)));
        item.render(0);
        const start = sample();
        item.render(5400);
        const later = sample();
        item.render(0);
        const replay = sample();
        if (start.some((v,i)=>v!==replay[i])) throw Error("Weather replay is not deterministic");
        return start.reduce((sum,v,i)=>sum+Math.abs(v-later[i]),0);
    });
    if (phase[0].center < 200 || phase[1].left < phase[1].right + 40 ||
        phase[2].left < phase[2].right + 20 || phase[3].center > 100 ||
        globeCenters.some(value => value < 60) || !depthPass || weatherDelta.some(delta => delta < 12))
        throw Error(JSON.stringify({phase,globeCenters,depth,reverse,weatherDelta}));
    const range = document.querySelector("#weather-time");
    const output = document.querySelector("#weather-label");
    const play = document.querySelector("#play");
    const showWeather = document.querySelector("#show-weather");
    const renderTime = () => {
        const seconds = Number(range.value);
        const h = Math.floor(seconds/3600), m = Math.floor(seconds/60)%60;
        output.value = [h,m].map(value=>String(value).padStart(2,"0")).join(":");
        const weight = Number(showWeather.checked);
        galleryDraw.render(seconds,weight);
        materialDraws.forEach(item=>item.render(seconds,weight));
    };
    let timer;
    play.addEventListener("click",()=> {
        if (timer) {
            clearInterval(timer);
            timer = undefined;
        } else {
            timer = setInterval(()=>{
                range.value = (Number(range.value) + 30) % (Number(range.max) + 30);
                renderTime();
            },100);
        }
        play.textContent = timer ? "暂停天气" : "播放天气";
        play.setAttribute("aria-pressed",Boolean(timer));
    });
    range.addEventListener("input",renderTime);
    showWeather.addEventListener("change",renderTime);
    window.orbitResult={status:"PASS",phase,globeCenters,depth,materials,weatherDelta};
    document.body.dataset.status = "PASS";
} catch(error) {
    document.querySelector("#fault").textContent=String(error);
    window.orbitResult={status:"FAIL",error:String(error)};
    document.body.dataset.status = "FAIL";
}
</script></html>"""
target = Path(sys.argv[1])
target.write_text(html.replace("__PROFILES__", json.dumps(profiles))
                  .replace("__SHADER__", json.dumps(shader))
                  .replace("__GALLERY_DISTANCE__", str(gallery_distance)), encoding="utf-8")
print(f"Wrote {target}")
