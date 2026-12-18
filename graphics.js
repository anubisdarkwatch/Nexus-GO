const icons={
 play:'M7 4l13 8-13 8z',
 close:'M6 6l12 12M6 18 18 6',
 palette:'M12 2a10 10 0 1 0 0 20c2 0 2-2 1.4-3.2C12 16 14 14 16 14h2c6 0 5-12-6-12ZM7 10h.3M10 6.7h.3M15 7h.3M6.7 14h.3',

 chip:'M6 4h12q2 0 2 2v12q0 2-2 2H6q-2 0-2-2V6q0-2 2-2ZM9 9h6v6H9zM9 2v2m6-2v2M9 20v2m6-2v2M2 9h2m-2 6h2M20 9h2m-2 6h2',
 apps:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
 book:'M12 6Q7 3 2 5v14q5-2 10 1 5-3 10-1V5q-5-2-10 1v14',
 git:'M9 21v-3q0-2 1-2.5C6 15 3 14 3 9q0-2 1.6-3.5Q4 4 5 2q2 0 4 1.6a14 14 0 016 0Q17 2 19 2q1 2 .4 3.5Q21 7 21 9c0 5-3 6-7 6.5q1 .5 1 2.5v3M9 19Q5 20 4 17l-2-1',
 shield:'M12 2 3 6v5q0 7 9 11 9-4 9-11V6zM8 12l3 3 5-6',
 sliders:'M3 6h4m4 0h10M3 18h10m4 0h4M9 4a2 2 0 100 4 2 2 0 000-4ZM15 16a2 2 0 100 4 2 2 0 000-4ZM3 12h12m4 0h2M17 10a2 2 0 100 4 2 2 0 000-4Z',
 download:'M12 3v12m-5-5 5 5 5-5M3 15v4q0 2 2 2h14q2 0 2-2v-4',
 restore:'M3 4v5h5M3 9a9 9 0 1 1 1 9M12 7v5l3 2',chevron:'M6 9l6 6 6-6',plus:'M12 5v14M5 12h14',
 folder:'M3 18V6a2 2 0 012-2h5l2 3h7a2 2 0 012 2v2M3 19l3-8h16l-3 9H4q-1 0-1-1Z',
 plug:'M9 3v5m6-5v5M5 8h14M7 8v4a5 5 0 0010 0V8M12 17v5',
 usb:'M12 18V2l-2.5 3m2.5-3 2.5 3M12 16 6 12v-2M12 13l6-4V7M6 7a1.5 1.5 0 100 3 1.5 1.5 0 000-3ZM16.5 4h3v3h-3zM12 18a2 2 0 100 4 2 2 0 000-4Z',
 lock:'M5 10h14v11H5zM8 10V7a4 4 0 018 0v3M12 15v2',check:'M5 12l5 5L20 7'
};
export function decorate(){
 for(const el of document.querySelectorAll('[data-i]')){
  el.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round"><path d="'+icons[el.dataset.i]+'"/></svg>';
 }
}
