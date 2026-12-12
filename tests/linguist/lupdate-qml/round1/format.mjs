export function price(value) {
    return qsTranslate("Format", "%1 dollars").arg(value.toFixed(2));
}

export const pattern = /\d+(\.\d+)?/g;
