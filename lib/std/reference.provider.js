// The world's cells, std.reference's: an effect provider.
export const reference = () => {
  const cells = [];
  const at = (r) => {
    const i = Number(r.a[0]);
    if (!(i >= 0 && i < cells.length)) throw new Error("heff: not a reference");
    return i;
  };
  return (p, k) => {
    const a = p.a;
    switch (p.$) {
      case "NewReference": cells.push(a[0]); return k(a[1]({ $: "MkReference", a: [BigInt(cells.length - 1)] }));
      case "ReadReference": return k(a[1](cells[at(a[0])]));
      case "WriteReference": cells[at(a[0])] = a[1]; return k(a[2]);
      case "ModifyReference": { const i = at(a[0]); cells[i] = a[1](cells[i]); return k(a[2]); }
      default: throw new Error("heff: not an operation of reference: " + (p && p.$));
    }
  };
};
