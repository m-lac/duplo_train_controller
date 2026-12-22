// Station roof canopy 8x8 Duplo studs = 4x4 scad units (~127x127 mm), adapted 2026-12-20
// from roof_terracotta_EB_mod2.scad by Ed Breuer / pedrosk
// (Thingiverse thing:1428521), CC BY-NC-SA 4.0 -- credit retained below.
// Changes: lenth/width 3x3 -> 4x4 (scad unit = 2x2-stud brick, 31.66 mm; 8 studs = 4 units); underside clutch/support geometry
// disabled so the panel is an open canopy over a station building.
// NOTE author warns sizes above 9x4 behave unstably in the original;
// shingle skin itself is a simple tiled loop and should scale, but this
// has NOT been rendered/printed yet -- verify in OpenSCAD before slicing.



//DEVELOPED BY ED BREUER for his daughters Tunde and Reka
//On March 17th 2016
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++

//NOTE: ALL Work if protected by Creative Commons <a href="https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode" >Attribution-NonCommercial-ShareAlike 4.0 International Public License</a>. None of the work presented here is imitate to work of others or be reproduced by 3D printing commercially. If any work is to be used in any adaptation a proper credit is due. It is also important that this is not a LEGO, or DUPLO block under no means and should not be understood that way. I have a great respect to work that LEGO done over years and I do not wish their original work to be copied under no circumstance. All the work presented here is a presentation of creativity and creating a toy for my personal use.




//Some parts may be based on work of Mr.  Domonoky

//Shingle_Delta - added variable based on recommendation of Neon22 http://www.thingiverse.com/Neon22/designs 


//****!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!! ******
//SET THIS!!! FOR SIZE
//**************************
	lenth=4; //gets crazy at 9 (@4width)
   width=4; //at 4 or 6 it gets filled
//*************************
//!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
//!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

//NOTE: use lenth=9; and width=4 as maximum, I experienced some unstable behaviour if set bigger.

//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//NOTES ON CENTER KNOB SHIFT
//this goes by knob offsets becase a regular cube has four (4) square inside
//a knob (on the side) is in the middle of each square
//an intersection of the imaginary extentions of the knobs in each square is a center of each circle
//that makes a knob (on the inner side) in a 1/4 of the regular side lenth
//
//+-+--+-+
//|()  ()|
//+      +
//|  (O) |
//+      +
//|()  ()|
//+-+--+-+
//++++++++++++++++++++++++++++++++++++++++++++++
//*************************************************************
// MEASUREMENTS
//wall=1.5mm thick 
//9.2 (9.3) -> 4.6 //top knob outside diam
//6.9 -> 3.45 //top knob inner diam
// the little spacer on the side
//(1.35mm thick used for knob)
//3.4 total (wall + knob)
//2.5 (knob sticking out) 
//*******************************************************
//the duplo itself
// parameters are: 
// width: 1 =standard 4x4 duplo with.
// length: 1= standard 4x4 duplo length
// height: 1= minimal duplo height
// nibbles: true or false
//************************************************************************

//EB moved the parameter size definition here 
//size definitions


   top_tall=2.0; //for the top piece of the gate
   tall=1;
   wall=3; //how tall the middsection sides are. Shifts the module up and down; set to -1.5 to be at z=0 at center
   x_arch_scale=1.31; //scale factor for the oval
   z_arch_scale=1.8; //scale factor for the oval

	ns = 8.4;  //nibble start offset
 	no = 6.53; //nibbleoffset
	nbo = 16; // nibble bottom offset
   n_nible=16.8;
   nibble_high=4.9;

duplowidth = 31.66;
duplolength=31.66;
duploheight=9.6;
duplowall = 1.55;

//**********************************************
//SIDE KNOB CONSTANTS
//***********************************************
   knob_th=1.35;
   knob_stickout=4.2;//2.5;
   knob_offset=7.9; //8.3
   inner_knob_spacing=18; //mm
   upper_knob_start=8.9;
//*********************************************
//UPPER CYLINDER CONSTANTS
//*********************************************
   cyl_offset=8; //determined experimentaly
   OR=4.6; //outer diag of top cylinder //4.7 default //4.3 was loose
   IR=3.2; //Inside radius              //3.4 default
   Y_test_shift=1.0; //(1.3); //this shifts the cylinder to help place between butom cynder to check on spacing
//*********************************************
//BOTOM MAIN CYLINDER CONSTANTS
//*********************************************
   botom_OR=6.5;
   botom_IR=5.3;
//*********************************************
//Shingle CYLINDER CONSTANTS
//*********************************************
   shingle_OR=duplowidth/8; //4.6; //outer diag of top cylinder //4.7 default //4.3 was loose
   shingle_IR=2.7; //3.2; //Inside radius              //3.4 default
   shingle_OR_h=duplowidth/4 ;//originaly 4.5;
   shingle_IR_h=duplowidth/4;
   shingle_tilt=-6; //(1.3); //this shifts the cylinder to help place between butom cynder to check on spacing
   OR_Correction=0;
   IR_Correction=0;
   Shingle_Delta=0.1;


   //EB
   supportwith=3;


//************************************************
// MAIN CALLS
//+++++++++++++++++++++++++++++++++++++++++++++++++++
roof_trim();
// main_box(); // station canopy: underside left open, station building goes under the roof
//************************************************************************************************************
//************************************************************************************************************


//*************************************
//----bottom part---
//*************************************
//!!!!! the cubes are CENTERED !!!!!
//*************************************
//next line draws the MAIN botom box 
module main_box()
{
translate([0,0,(-duploheight*wall*tall)-(duploheight/2*top_tall)-duploheight/2]) bottom(lenth,width,tall);
}


//*************************************
//print side knobs on the botom
//*************************************
// botom_knobs(); // canopy: no Duplo clutch underside 


//*******************************************************************************************************
//*******************************************************************************************************

//***********************************************
//TRIMMED ROOF
//************************************************
module roof_trim()
{
//intersection()
 {

translate([0,0,(-duploheight*wall*tall)-(duploheight/2*top_tall)+duploheight/2-2*shingle_OR]) cube([duplolength*lenth,duplowidth*width,shingle_OR],true);

 shingle_sets();
}
}


//**********************************************
// Adding side knobs on the botom
//**********************************************
module botom_knobs()
{
 for (i=[0:lenth-1])
 {
  for (j=[0:width-1])
  {
 translate ([(duplolength/2-knob_offset)+(i*2*knob_offset),0,(-duploheight*wall*tall)-(duploheight/2*top_tall)-duploheight/2])x_knobs();
   translate ([-1*(duplolength/2-knob_offset)-(i*2*knob_offset),0,(-duploheight*wall*tall)-(duploheight/2*top_tall)-duploheight/2])x_knobs();
   translate ([0,(duplowidth/2-knob_offset)+(j*2*knob_offset),(-duploheight*wall*tall)-(duploheight/2*top_tall)-duploheight/2]) y_knobs();
   translate ([0,-1*(duplowidth/2-knob_offset)-(j*2*knob_offset),(-duploheight*wall*tall)-(duploheight/2*top_tall)-duploheight/2])y_knobs();
  }
 }
}





//*********************************************************
//building supports in x ans y -- DISABLED for canopy (would fill the underside)
if(false)
//*********************************************************
// support in j lenght
for(j=[1:lenth])
{
 for(i=[0:width-1])
 {
//shifting left; positive nbo parameter //***
translate([(j-1)*nbo,-duplowidth/2+nbo,(-duploheight*wall*tall)-(duploheight*top_tall)+duploheight/2]) bottom_support(); 



//this shifts a crossline up center 
translate([0,-duplowidth/2*i,(-duploheight*wall*tall)-(duploheight*top_tall)+duploheight/2]) cube([duplowidth*lenth,duplowall, duploheight], center=true);

//shifting right; negative nbo parameter //***
translate([(j-1)*-nbo,-duplowidth/2+nbo,(-duploheight*wall*tall)-(duploheight*top_tall)+duploheight/2]) bottom_support();

//this shifts a crossline down from center
translate([0,duplowidth/2*i,(-duploheight*wall*tall)-(duploheight*top_tall)+duploheight/2]) cube([(duplowidth*lenth),duplowall, duploheight], center=true);
 }
}



//**************************************
// ------------------------------------------------------------------------------ 
// bottom part
//****************************************

module y_knobs()
{
 difference()
 {
 cube([lenth*duplowidth,knob_th,tall*duploheight],true);
 cube([lenth*duplowidth-(knob_stickout+duplowall),knob_th+0.2,tall*duploheight+0.2],true);
 }
}


module x_knobs()
{
 difference()
 {
 cube([knob_th,width*duplowidth,tall*duploheight],true);
 cube([knob_th+0.2,width*duplowidth-(duplowall+knob_stickout),tall*duploheight+0.2],true);
 }
}


//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// Botom
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
module bottom(width,length,height,nibbles) 
{
	//size definitions

	difference() {
		cube([width*duplowidth,length*duplolength,height*duploheight],true);
		translate([0,0,-duplowall]) 	
			cube([width*duplowidth - 2*duplowall,length*duplolength-2*duplowall,height*duploheight],true);
		//	cube([width*duplowidth - duplowall,length*duplolength-duplowall,height*duploheight],true); // more accurate?
	}
//}

// Inside bottom cylinders that lock the top in.
//not needed for top of the door
	//nibble bottom
	for(j=[1:length])
	{
		for (i = [1:width])
		{//translate(v=[0,duplolength/2-duplowall/2,-duploheight/2]) rotate(a=90, v=[1,0,0]) cylinder(h=duplowallx3+0.2, r=duplolength/4, center=true); 
			translate([(i-1)*nbo,(j-1)*nbo,0]) duplobottomnibble(height*duploheight);
			translate([(i-1)*-nbo,(j-1)*-nbo,0]) duplobottomnibble(height*duploheight);
			translate([(i-1)*-nbo,(j-1)*nbo,0]) duplobottomnibble(height*duploheight);
			translate([(i-1)*nbo,(j-1)*-nbo,0]) duplobottomnibble(height*duploheight);
		}
	}

}

//*******************************************************
module duplobottomnibble(height)
{
	difference() {
		cylinder(r=botom_OR,h=height,center=true,$fs = 0.01);
		cylinder(r=botom_IR,h=height+1,center=true,$fs = 0.01);
	}
}

//*************************************
//bottom module anti sag support
//****************************************
//**
module bottom_support()
{
cube ([duplowall, duplowidth*width, duploheight], center=true);
//cube ([duplowidth*width,duplowall, duploheight], center=true);
} 


//**************************************************************	
module shingle()
{
	difference() {
		cylinder(r=shingle_OR,shingle_OR_h-OR_Correction,center=true,$fs = 0.01);// 4.7 ->4.6

      cylinder(r=shingle_IR,shingle_IR_h+IR_Correction+Shingle_Delta,center=true,$fs = 0.01);

	}
}

//****************************************

module shingle_sets()
{
//imax=duplolength*lenth/shingle_OR;
imax=duplolength*lenth/shingle_OR;
jmax=duplowidth*width/shingle_OR_h;
	    	for(j=[0:(jmax-1)])
         {
		for (i = [1:(imax)/2])
		{

		translate([(-duplolength/2*lenth-shingle_OR)+(2*shingle_OR*i),(-duplowidth/2*width+shingle_OR_h/2)+(shingle_OR_h*j),(-duploheight*wall*tall*Y_test_shift)-(duploheight/2*top_tall)-shingle_OR/2+duplowall]) rotate(a=90, v=[1,0,0]) rotate(a=shingle_tilt, v=[1,0,0]) shingle();
		}
	}
}