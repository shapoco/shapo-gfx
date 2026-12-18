// ShapoGFX demo pages: the header, the demo tabs and the frame buffer size
// selector, shared by docs/example/<name>/index.html.
//
// buildDemoPage({ demo: 'demo3d', sizes: ['480x320', '320x240', '960x640'] })
//
// Puts them at the top of <div class="page">, before the <canvas id="screen">.
// demo: the directory name of the page (selects its tab).
// sizes: the ?screen=WxH choices, the default first; leave it out when the demo
//   has a fixed size.

'use strict';

// The directory of this script, which is the root of the site
const SITE_ROOT = new URL('./', document.currentScript.src);

const SITE_DEMOS = [
  { dir: 'demo2d', label: 'Graphics2D' },
  { dir: 'demorig', label: '2D Rig' },
  { dir: 'demo3d', label: 'Graphics3D' },
  { dir: 'shader3d', label: 'Shaders' },
  { dir: 'grassland3d', label: 'Grassland3D' },
];

const SITE_REPOSITORY = 'https://github.com/shapoco/shapo-gfx';

function buildDemoPage(opts) {
  const page = document.querySelector('.page');
  const first = page.firstChild;
  const add = (el) => page.insertBefore(el, first);
  const make = (tag, className, text) => {
    const el = document.createElement(tag);
    if (className) el.className = className;
    if (text) el.textContent = text;
    return el;
  };

  // Logo (to the repository) and the page name
  const header = make('header', 'site-header');
  const logo = make('a', 'logo');
  logo.href = SITE_REPOSITORY;
  logo.title = 'ShapoGFX on GitHub';
  const img = make('img');
  img.src = new URL('image/header-logo.png', SITE_ROOT).href;
  img.alt = 'ShapoGFX';
  img.width = 201;
  img.height = 36;
  logo.appendChild(img);
  header.appendChild(logo);
  header.appendChild(make('span', 'subtitle', 'Live Demos'));
  add(header);

  // Demo tabs
  const nav = make('nav', 'demo-nav');
  for (const d of SITE_DEMOS) {
    const a = make('a', d.dir === opts.demo ? 'active' : '', d.label);
    a.href = new URL(`example/${d.dir}/`, SITE_ROOT).href;
    nav.appendChild(a);
  }
  add(nav);
  const active = nav.querySelector('.active');
  // On a narrow screen the tabs scroll sideways: bring the current one into view
  if (active && nav.scrollWidth > nav.clientWidth) {
    nav.scrollLeft = active.offsetLeft - (nav.clientWidth - active.offsetWidth) / 2;
  }

  // Frame buffer sizes (?screen=WxH)
  if (opts.sizes && opts.sizes.length) {
    const query = new URLSearchParams(location.search).get('screen');
    const current = (query || opts.sizes[0]).trim().toLowerCase().replace(/[*\s]/g, 'x');
    const sizes = make('nav', 'size-nav');
    opts.sizes.forEach((size, i) => {
      const a = make('a', size === current ? 'active' : '', size);
      a.href = i === 0 ? location.pathname : `?screen=${size}`;
      sizes.appendChild(a);
    });
    add(sizes);
  }
}
