// One tile per command, fixed 32-byte ready/valid packets. K chunks are 8 deep.
// A command owns its buffers until the last result packet is accepted.
module stream #(parameter integer D=4, BANKS=2) (
    input logic clk, reset, pause, cmd_valid,
    output logic cmd_ready,
    input logic [3:0] rows, cols,
    input logic [15:0] depth,
    input logic in_valid,
    output logic in_ready,
    input logic [255:0] in_data,
    output logic out_valid, out_last,
    input logic out_ready,
    output logic [255:0] out_data,
    output logic [1:0] occupancy,
    output logic advancing
);
    localparam integer PACKETS=D/2, RESULTS=D*D/8;
    localparam integer PB=$clog2(PACKETS), RB=$clog2(RESULTS);
    logic active, draining, rd, wr;
    logic [3:0] r, c;
    logic [15:0] to_load, to_run;
    logic [PB-1:0] packet;
    logic [RB-1:0] result;
    logic [4:0] phase;
    logic [128*D-1:0] storage [0:BANKS-1];
    wire [128*D-1:0] current = storage[BANKS==1 ? 0 : rd];
    wire [4:0] steps = (to_run >= 8) ? 5'd8 : to_run[4:0];
    wire [8*D-1:0] west, north;
    wire [32*D*D-1:0] sums;
    // Pause freezes compute. An independent memory port can still make progress.
    assign cmd_ready = !active && !reset;
    assign in_ready = active && !reset && to_load!=0 && occupancy<2'(BANKS);
    assign advancing = active && !reset && !pause && occupancy!=0;
    assign out_valid = draining && !reset;
    assign out_last = out_valid && result==RB'(RESULTS-1);
    assign out_data = sums[256*result +: 256];
    wire push = in_ready && in_valid && packet==PB'(PACKETS-1);
    wire pop = advancing && phase==steps+{1'b0,r}+{1'b0,c}-3;
    wire clear = reset || (cmd_valid && cmd_ready);
    for (genvar i=0;i<D;i++) begin: lane
        wire [4:0] p = phase-5'(i);
        wire [8*2*D-1:0] pair_data=current[p[2:0]*16*D +: 16*D];
        assign west[i*8 +: 8] = (p<steps && i<r) ? pair_data[i*8 +: 8] : 0;
        assign north[i*8 +: 8] = (p<steps && i<c) ? pair_data[(D+i)*8 +: 8] : 0;
    end
    systolic #(.D(D)) array_core(.clk,.clear,.advance(advancing),.west,.north,.sums);
    always_ff @(posedge clk) begin
        if (clear) begin
            active <= !reset;
            draining <= 0;
            r <= rows; c <= cols;
            to_run <= depth; to_load <= depth;
            occupancy <= 0; packet <= 0; result <= 0;
            rd <= 0; wr <= 0; phase <= 0;
        end else begin
            if (in_ready && in_valid) begin
                storage[BANKS==1 ? 0 : wr][packet*256 +: 256] <= in_data;
                packet <= packet+1'b1;
            end
            if (push) begin
                wr <= !wr;
                to_load <= (to_load>8) ? to_load-8 : 0;
            end
            if (advancing) phase <= phase+1'b1;
            if (pop) begin
                rd <= !rd;
                phase <= 0;
                to_run <= (to_run>8) ? to_run-8 : 0;
                if (to_run<=8) draining <= 1;
            end
            case ({push,pop})
                2'b10: occupancy <= occupancy+1'b1;
                2'b01: occupancy <= occupancy-1'b1;
                default: occupancy <= occupancy;
            endcase
            if (out_valid && out_ready) begin
                result <= result+1'b1;
                if (out_last) begin active<=0; draining<=0; end
            end
        end
    end
endmodule
