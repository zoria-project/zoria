import {a} from './a.js';

const LIMIT = 3;
const re = /["'(]+/g;
/** Says. */
export class Thing {
  constructor(x) {
    this.x = x;
    const y = x
        .map((v) => v + 1)
        .filter(Boolean);
    if (y == null) return;
    for (const v of y) {
      console.log(`a ${v} "b"`);
    }
    const {b, ...rest} = {
      b: 1,
      c: 'it',
    };
    call(function() {
      return 1;
    });
    const f = async () => {
      await x;
    };
  }
}
