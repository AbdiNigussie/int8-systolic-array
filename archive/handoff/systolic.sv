// Signed INT8 times INT8, output-stationary INT32. Lane 0 uses the LSBs.
// The controller supplies skewed boundary data. clear wins over a stall.
module systolic #(parameter integer D=4) (
    input logic clk, clear, advance,
    input logic [8*D-1:0] west, north,
    output logic [32*D*D-1:0] sums
);
    wire signed [7:0] a [0:D-1][0:D];
    wire signed [7:0] b [0:D][0:D-1];
    for (genvar i=0; i<D; i++) begin : row
        assign a[i][0] = west[8*i +: 8];
        assign b[0][i] = north[8*i +: 8];
        for (genvar j=0; j<D; j++) begin : col
            logic signed [31:0] acc;
            logic signed [15:0] product;
            logic signed [7:0] east_reg, south_reg;
            assign a[i][j+1] = east_reg;
            assign b[i+1][j] = south_reg;
            assign product = a[i][j] * b[i][j];
            assign sums[32*(D*i+j) +: 32] = acc;
            always_ff @(posedge clk) begin
                if (clear) begin
                    east_reg <= 0;
                    south_reg <= 0;
                    acc <= 0;
                end else if (advance) begin
                    east_reg <= a[i][j];
                    south_reg <= b[i][j];
                    acc <= acc + {{16{product[15]}}, product};
                end
            end
        end
    end
endmodule
